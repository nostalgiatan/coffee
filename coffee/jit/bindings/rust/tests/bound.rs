mod common;

use cfjit::{Context, Result};
use common::{DIGITS, fails};
use std::path::Path;
use std::process::Command;
use std::sync::OnceLock;
use std::thread;

fn image() -> &'static [u8] {
    static IMAGE: OnceLock<Vec<u8>> = OnceLock::new();
    IMAGE.get_or_init(|| {
        if std::env::var_os("CFJIT_BOUND").is_some() {
            return common::fixture("CFJIT_BOUND");
        }
        let path = Path::new(env!("CARGO_TARGET_TMPDIR")).join("bound.cflib");
        let status = Command::new("coffee2")
            .args([
                "../../tests/bound_fixture.cf",
                "-j",
                "1",
                "--verify",
                "--emit-lib=runtime",
                "-o",
            ])
            .arg(&path)
            .status()
            .unwrap();
        assert!(status.success());
        std::fs::read(path).unwrap()
    })
}

#[test]
fn checked_arity_batch_and_reuse() -> Result<()> {
    let ctx = Context::new()?;
    unsafe { ctx.load(image())? };
    fails(ctx.bind_i64("", 0), -1);
    fails(ctx.bind_i64("zero\0suffix", 0), -1);
    fails(ctx.bind_i64("eight", 9), -1);
    fails(ctx.bind_i64("clear", 0), -2);
    fails(ctx.bind_i64("two", 1), -2);
    let transform = ctx.bind_i64("transform", 1)?;
    let inputs = [-4, 0, 2];
    let mut outputs = [77; 3];
    unsafe {
        assert_eq!(ctx.bind_i64("zero", 0)?.call(&[])?, -9_000_000_001);
        assert_eq!(ctx.bind_i64("eight", 8)?.call(&DIGITS)?, 12_345_678);
        fails(transform.call(&[]), -2);
        fails(transform.call(&[1; 9]), -1);
        fails(transform.map(&[], 1), -1);
        fails(ctx.bind_i64("bump", 1)?.map(&inputs, 2), -2);
        fails(transform.map_into(&inputs, &mut outputs[..2], 1), -1);
        fails(transform.map_into(&inputs, &mut outputs, 17), -1);
        assert_eq!(outputs, [77; 3]);
        transform.map_into(&inputs, &mut outputs, 2)?;
        assert_eq!(outputs, [-4, 28, 44]);
        assert_eq!(transform.map(&inputs, 1)?, outputs);
    }
    ctx.close()?;
    fails(unsafe { transform.call(&[1]) }, -1);
    Ok(())
}

#[test]
fn bound_calls_never_follow_a_replacement() -> Result<()> {
    let ctx = Context::owner_new()?;
    let data = image();
    let old = unsafe { ctx.load(data)? };
    let bound = ctx.bind_i64("transform", 1)?;
    fails(unsafe { ctx.owner_replace(old, b"bad") }, -1);
    thread::scope(|scope| {
        for _ in 0..4 {
            scope.spawn(move || {
                for i in 0..128 {
                    assert_eq!(unsafe { bound.call(&[i]) }.unwrap(), 8 * i + 28);
                }
            });
        }
    });
    let new = unsafe { ctx.owner_replace(old, data)? };
    let mut out = [17];
    fails(unsafe { bound.call(&[1]) }, -2);
    fails(unsafe { bound.map_into(&[1], &mut out, 1) }, -2);
    assert_eq!(out, [17]);
    let current = ctx.bind_i64("transform", 1)?;
    assert_eq!(unsafe { current.call(&[1])? }, 36);
    ctx.unload(new)?;
    unsafe { ctx.load(data)? };
    fails(unsafe { current.call(&[1]) }, -2);
    ctx.owner_drain()?;
    ctx.close()
}
