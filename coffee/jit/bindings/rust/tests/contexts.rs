mod common;

use cfjit::{Context, Result};
use common::{DIGITS, fails, fixture};
use std::sync::Barrier;
use std::thread;

// Only use the trusted test modules and known invalid test vectors in this host.
#[test]
fn checked_entries_and_map() -> Result<()> {
    let ctx = Context::new()?;
    unsafe {
        fails(ctx.load(b"bad"), -1);
        ctx.load(&fixture("CFJIT_PLUGIN"))?;
        assert_eq!(ctx.call_i64("zero", &[])?, -9_000_000_001);
        assert_eq!(ctx.call_i64("checked_entry", &[-1])?, -27);
        assert_eq!(ctx.call_i64("two", &[i64::MIN, 0])?, i64::MIN);
        for (n, name) in ["three", "four", "five", "six", "seven", "eight"]
            .iter()
            .enumerate()
        {
            let args = &DIGITS[..n + 3];
            let expected = args.iter().fold(0, |v, x| v * 10 + x);
            assert_eq!(ctx.call_i64(name, args)?, expected);
        }
        ctx.call_void("check_eight", &DIGITS)?;
        assert_eq!(ctx.call_i64("bump", &[41])?, 41);
        assert_eq!(ctx.call_i64("bump", &[1])?, 42);
        ctx.call_void("clear", &[])?;
        assert_eq!(ctx.call_i64("bump", &[1])?, 1);

        fails(ctx.call_i64("zero\0suffix", &[]), -1);
        fails(ctx.call_void("clear\0", &[]), -1);
        fails(ctx.call_i64("eight", &[1; 9]), -1);
        fails(ctx.call_i64("missing", &[]), -2);
        fails(ctx.call_i64("two", &[1]), -2);
        fails(ctx.call_i64("mixed", &[1, 2, 3]), -2);
        fails(ctx.call_i64("narrow", &[]), -2);
        fails(ctx.call_i64("clear", &[]), -2);
        fails(ctx.call_void("zero", &[]), -2);

        fails(ctx.map_i64("transform\0", &[1], 1), -1);
        fails(ctx.map_i64("transform", &[], 1), -1);
        for workers in [0, 17] {
            fails(ctx.map_i64("transform", &[1], workers), -1);
        }
        fails(ctx.map_i64("bump", &[1], 1), -2);
        for workers in [1, 2, 16] {
            assert_eq!(
                ctx.map_i64("transform", &[-4, 0, 2], workers)?,
                [-4, 28, 44]
            );
        }
    }
    ctx.close()
}

#[test]
fn swap_reclaims_only_on_success() -> Result<()> {
    let ctx = Context::new()?;
    unsafe {
        let old = ctx.load(&fixture("CFJIT_PLUGIN"))?;
        fails(ctx.swap(old, b"bad"), -1);
        assert_eq!(ctx.call_i64("bump", &[3])?, 3);
        let new = ctx.swap(old, &fixture("CFJIT_SAMPLE"))?;
        fails(ctx.unload(old), -1);
        assert_eq!(ctx.call_i64("two", &[40, 2])?, 42);
        ctx.unload(new)
    }
}

#[test]
fn replace_unload_close_and_reuse() -> Result<()> {
    let ctx = Context::new()?;
    let other = Context::new()?;
    let sample = fixture("CFJIT_SAMPLE");
    unsafe {
        let old = ctx.load(&fixture("CFJIT_PLUGIN"))?;
        let separate = other.load(&sample)?;
        fails(other.unload(old), -1);
        fails(ctx.replace(separate, &sample), -1);
        fails(ctx.replace(old, b"bad"), -1);
        assert_eq!(ctx.call_i64("bump", &[42])?, 42);

        let new = ctx.replace(old, &sample)?;
        assert_ne!(old, new);
        fails(ctx.replace(old, &sample), -1);
        fails(ctx.call_i64("bump", &[1]), -2);
        ctx.unload(old)?;
        fails(ctx.unload(old), -1);
        assert_eq!(ctx.call_i64("two", &[2, 3])?, 5);
        ctx.unload(new)?;
        fails(ctx.call_i64("two", &[2, 3]), -2);
        let live = ctx.load(&sample)?;
        fails(ctx.unload(new), -1);
        ctx.close()?;
        fails(ctx.close(), -1);
        fails(ctx.unload(live), -1);
        fails(ctx.load(&sample), -1);
        fails(ctx.call_void("clear", &[]), -1);
        assert_eq!(other.call_i64("two", &[4, 5])?, 9);
    }
    Ok(())
}

#[test]
fn shared_calls_and_busy_retry() -> Result<()> {
    let ctx = Context::new()?;
    unsafe { ctx.load(&fixture("CFJIT_PLUGIN"))? };
    let start = Barrier::new(4);
    thread::scope(|scope| {
        for _ in 0..4 {
            scope.spawn(|| {
                start.wait();
                for x in 0..100 {
                    assert_eq!(
                        retry(|| unsafe { ctx.call_i64("transform", &[x]) }),
                        8 * x + 28
                    );
                    retry(|| unsafe { ctx.call_i64("bump", &[1]) });
                }
            });
        }
    });
    assert_eq!(unsafe { ctx.call_i64("bump", &[0])? }, 400);
    ctx.close()
}

fn retry(call: impl Fn() -> Result<i64>) -> i64 {
    for _ in 0..10_000 {
        match call() {
            Ok(value) => return value,
            err => fails(err, -6),
        }
        thread::yield_now();
    }
    panic!("context remained busy");
}

#[test]
fn close_during_replace() -> Result<()> {
    let ctx = Context::new()?;
    let old = unsafe { ctx.load(&fixture("CFJIT_PLUGIN"))? };
    let sample = fixture("CFJIT_SAMPLE");
    thread::scope(|scope| {
        let edit = scope.spawn(|| unsafe { ctx.replace(old, &sample) });
        // A missing entry never pins the module. The edit may finish between
        // any two calls, so unloading or closing after it finishes is valid.
        let mut closed = false;
        while !edit.is_finished() {
            let err = unsafe { ctx.call_i64("missing", &[]) }.unwrap_err();
            if err.code == -6 {
                if let Err(err) = ctx.unload(old) {
                    assert_eq!(err.code, -2, "{err}");
                }
                match ctx.close() {
                    Ok(()) => closed = true,
                    err => {
                        fails(err, -6);
                        eprintln!("close returned busy during replacement");
                    }
                }
                break;
            }
            assert_eq!(err.code, -2, "{err}");
            thread::yield_now();
        }
        let current = edit.join().unwrap()?;
        if !closed {
            assert_eq!(unsafe { ctx.call_i64("zero", &[])? }, -9_000_000_001);
            ctx.close()?;
        }
        fails(ctx.unload(current), -1);
        Ok(())
    })
}
