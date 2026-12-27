mod common;

use cfjit::{Context, Result};
use common::{DIGITS, fails, fixture};
use std::io::{Read, Write, pipe};
use std::os::fd::AsRawFd;
use std::path::Path;
use std::process::Command;
use std::sync::{Arc, Barrier};
use std::thread;

// Only use the trusted test modules and known invalid test vectors in this host.
#[test]
fn call_names_and_diagnostics() -> Result<()> {
    let ctx = Context::owner_new()?;
    unsafe {
        ctx.load(&fixture("CFJIT_SAMPLE"))?;
        for len in [1, 62, 63, 64, 65, 8192] {
            let name = "x".repeat(len);
            let err = ctx.call_i64(&name, &[]).unwrap_err();
            assert_eq!(err.code, -2);
            assert_eq!(err.message, "no matching module entry () -> int");
            let err = ctx.call_void(&name, &[1, 2]).unwrap_err();
            assert_eq!(err.code, -2);
            assert_eq!(err.message, "no matching module entry (int, int) -> void");
            fails(ctx.call_i64(&format!("two\0{name}"), &[1, 2]), -1);
            fails(ctx.call_void(&format!("clear\0{name}"), &[]), -1);
        }
        assert_eq!(ctx.call_i64("two", &[19, 23])?, 42);
        ctx.call_void("clear", &[])?;
        ctx.close()?;
        let err = ctx.call_i64("two", &[19, 23]).unwrap_err();
        assert_eq!(err.code, -1);
        assert_eq!(err.message, "invalid context, name or result pointer");
    }
    Ok(())
}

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
fn owner_replace_rolls_back_and_reclaims_when_idle() -> Result<()> {
    let ordinary = Context::new()?;
    let ctx = Context::owner_new()?;
    let other = Context::owner_new()?;
    let sample = fixture("CFJIT_SAMPLE");
    unsafe {
        let plain = ordinary.load(&sample)?;
        fails(ordinary.owner_replace(plain, &sample), -1);
        fails(ordinary.owner_drain(), -1);
        let old = ctx.load(&fixture("CFJIT_PLUGIN"))?;
        fails(other.owner_replace(old, &sample), -1);
        assert_eq!(ctx.call_i64("bump", &[40])?, 40);
        fails(ctx.owner_replace(old, b"bad"), -1);
        ctx.owner_drain()?;
        assert_eq!(ctx.call_i64("bump", &[2])?, 42);

        let new = ctx.owner_replace(old, &sample)?;
        assert_ne!(new, old);
        ctx.owner_drain()?;
        fails(ctx.owner_replace(old, &sample), -1);
        fails(ctx.unload(old), -1);
        fails(ctx.call_i64("bump", &[1]), -2);
        assert_eq!(ctx.map_i64("transform", &[0, 1], 1)?, [28, 36]);

        // Ordinary replace still retains the old mapping, even on an owner.
        let live = ctx.replace(new, &sample)?;
        ctx.owner_drain()?;
        ctx.unload(new)?;
        ctx.close()?;
        fails(ctx.owner_drain(), -1);
        fails(ctx.owner_replace(live, &sample), -1);
    }
    Ok(())
}

#[test]
fn owner_drain_tracks_a_checked_call_across_publication() -> Result<()> {
    let image = Path::new(env!("CARGO_TARGET_TMPDIR")).join("owner.cflib");
    let status = Command::new("coffee2")
        .args(["../tests/owner.cf", "-j", "1", "--emit-lib=runtime", "-o"])
        .arg(&image)
        .status()
        .unwrap();
    assert!(status.success());
    let data = std::fs::read(image).unwrap();
    exercise_publication(&data, false)?;
    exercise_publication(&data, true)
}

fn exercise_publication(data: &[u8], prebound: bool) -> Result<()> {
    let ctx = Arc::new(Context::owner_new()?);
    let plugin = fixture("CFJIT_PLUGIN");
    let provider = unsafe { ctx.load(&plugin)? };
    assert_eq!(unsafe { ctx.call_i64("bump", &[1])? }, 1);
    let old = unsafe { ctx.load(data)? };
    let held = if prebound {
        Some(ctx.bind_i64("hold", 2)?)
    } else {
        None
    };
    let sample = fixture("CFJIT_SAMPLE");
    thread::scope(|scope| -> Result<()> {
        // Dropping the release writer also wakes the guest on an early exit.
        let (mut ready, notify) = pipe().unwrap();
        let (wait, mut release) = pipe().unwrap();
        let caller = Arc::clone(&ctx);
        let call = scope.spawn(move || unsafe {
            let args = [notify.as_raw_fd().into(), wait.as_raw_fd().into()];
            match held {
                Some(entry) => entry.call(&args),
                None => caller.call_i64("hold", &args),
            }
        });
        let mut signal = [0];
        ready.read_exact(&mut signal).unwrap();
        assert_eq!(&signal, b"!");
        ctx.owner_drain()?; // A live call alone does not count.
        fails(unsafe { ctx.owner_replace(provider, &sample) }, -5); // missing bump
        let current = unsafe { ctx.owner_replace(provider, &plugin)? };
        fails(ctx.owner_drain(), -6);
        let new = unsafe { ctx.owner_replace(old, data)? };
        let current = unsafe { ctx.owner_replace(current, &plugin)? };
        fails(ctx.owner_drain(), -6);
        fails(ctx.close(), -6);
        fails(ctx.unload(old), -2);
        release.write_all(&[41]).unwrap();
        assert_eq!(call.join().unwrap()?, 42);
        ctx.owner_drain()?;
        if let Some(entry) = held {
            fails(unsafe { entry.call(&[-1, -1]) }, -2);
        }
        fails(ctx.unload(old), -1);
        fails(ctx.unload(provider), -1);
        assert_eq!(unsafe { ctx.call_i64("bump", &[41])? }, 41);
        fails(ctx.unload(current), -2); // still imported by new
        ctx.unload(new)?;
        ctx.unload(current)
    })?;
    ctx.close()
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
