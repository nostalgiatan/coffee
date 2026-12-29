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
                "../../tests/fixtures/bound_fixture.cf",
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
fn binary64_uses_the_native_float_abi() -> Result<()> {
    let ctx = Context::owner_new()?;
    unsafe {
        let old = ctx.load(image())?;
        assert_eq!(ctx.call_f64("fp0", &[])?, -0.375);
        for x in [
            0.0,
            -0.0,
            f64::INFINITY,
            f64::NEG_INFINITY,
            f64::MIN_POSITIVE,
        ] {
            assert_eq!(ctx.call_f64("fp1", &[x])?.to_bits(), x.to_bits());
        }
        assert!(ctx.call_f64("fp1", &[f64::NAN])?.is_nan());
        assert_eq!(ctx.call_f64("fp2", &[0.25, -2.0])?, 2.25);
        assert_eq!(ctx.call_f64("fp3", &[0.5, -2.0, 3.5])?, -6.5);
        fails(ctx.bind_i64("fp1", 1), -2);
        fails(ctx.call_f64("fp_mixed", &[1.0, 2.0]), -2);
        fails(ctx.call_f64("fp_too_many", &[1.0; 5]), -1);
        let new = ctx.owner_replace(old, image())?;
        assert_eq!(ctx.call_f64("fp4", &[1.25, -0.5, 4.0, 0.125])?, 7.125);
        ctx.unload(new)?;
        fails(ctx.call_f64("fp0", &[]), -2);
    }
    ctx.close()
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

#[test]
fn scoped_generation_batch_and_panic_cleanup() -> Result<()> {
    let ctx = Context::owner_new()?;
    let old = unsafe { ctx.load(image())? };
    fails(ctx.with_i64::<1, _>(Some(old), "two", |_| ()), -2);
    fails(ctx.with_f64::<1, _>(None, "transform", |_| ()), -2);
    let zero = ctx.with_i64::<0, _>(Some(old), "zero", |f| unsafe { f.callable()() })??;
    assert_eq!(zero, -9000000001);
    let digits = ctx.with_i64::<8, _>(Some(old), "eight", |f| unsafe {
        f.callable()(1, 2, 3, 4, 5, 6, 7, 8)
    })??;
    assert_eq!(digits, 12345678);
    let new = ctx.with_i64::<2, _>(Some(old), "two", |entry| -> Result<_> {
        assert_eq!(unsafe { entry.call(&[40, 2])? }, 42);
        {
            let add = unsafe { entry.direct_callable() };
            assert_eq!((1..=10).try_fold(0, &add)?, 55);
            ctx.with_i64::<2, _>(Some(old), "two", |_| fails(add(1, 2), -2))?;
            assert_eq!(add(40, 2)?, 42);
        }
        {
            let add = unsafe { entry.callable() };
            assert_eq!((1..=10).try_fold(0, &add)?, 55);
            ctx.with_i64::<2, _>(Some(old), "two", |_| fails(add(1, 2), -2))?;
            assert_eq!(add(40, 2)?, 42);
        }
        let new = {
            let add = unsafe { entry.callable() };
            let new = unsafe { ctx.owner_replace(old, image())? };
            assert_eq!(add(40, 2)?, 42);
            new
        };
        assert_eq!(unsafe { entry.invoke(20, 22)? }, 42);
        assert_eq!(unsafe { entry.direct(20, 22)? }, 42);
        fails(ctx.close(), -6);
        fails(ctx.owner_drain(), -6);
        let mut out = [0; 3];
        unsafe { entry.batch_into(&[[1, 2], [20, -3], [0, 8]], &mut out)? };
        assert_eq!(out, [3, 17, 8]);
        fails(unsafe { entry.batch_into(&[[1, 2]], &mut out) }, -1);
        assert_eq!(out, [3, 17, 8]);
        entry.revoke()?;
        Ok(new)
    })??;
    ctx.owner_drain()?;
    fails(ctx.with_i64::<2, _>(Some(old), "two", |_| ()), -2);
    ctx.with_f64::<2, _>(Some(new), "fp2", |entry| -> Result<()> {
        assert_eq!(unsafe { entry.call(&[1.5, 0.25])? }, 1.25);
        assert_eq!(unsafe { entry.invoke(5.0, 1.25)? }, 3.75);
        assert_eq!(unsafe { entry.direct(5.0, 1.25)? }, 3.75);
        let subtract = unsafe { entry.callable() };
        assert_eq!(subtract(5.0, 1.25)?, 3.75);
        let mut out = [0.0; 2];
        unsafe { entry.batch_into(&[[1.5, 0.25], [0.0, 0.5]], &mut out)? };
        assert_eq!(out, [1.25, -0.5]);
        Ok(())
    })??;
    let unwind = std::panic::catch_unwind(|| {
        ctx.with_i64::<0, _>(None, "zero", |_| panic!("unwind after cleanup"))
    });
    assert!(unwind.is_err());
    ctx.unload(new)?;
    ctx.close()
}
