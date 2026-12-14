mod common;

use cfjit::{Mode, Result, run_i64, run_void};
use common::{DIGITS, fails, fixture};
use std::{env, path::PathBuf, thread};

const WORKER: Mode = Mode::Worker;
const SANDBOX: Mode = Mode::Sandbox { heap_mb: 64 };

fn executable() -> PathBuf {
    env::var_os("CFJIT_BIN").expect("set CFJIT_BIN").into()
}

#[test]
fn invalid_requests() {
    let exe = executable();
    let artifact = fixture("CFJIT_SAMPLE");
    for mode in [WORKER, SANDBOX] {
        let call = |name, args: &[i64], ms| run_i64(&exe, &artifact, name, args, mode, ms);
        fails(call("zero\0junk", &[], 0), -1);
        fails(call("zero", &[], -1), -1);
        fails(call("zero", &[], 2_147_483_648), -1);
        fails(call("eight", &[1; 9], 0), -1);
        fails(run_void(&exe, &artifact, "clear\0", &[], mode, 0), -1);
        fails(run_void("bad\0path", &artifact, "clear", &[], mode, 0), -1);
    }
    for heap_mb in [-1, 4097] {
        let mode = Mode::Sandbox { heap_mb };
        fails(run_void(&exe, &artifact, "clear", &[], mode, 0), -1);
    }
}

#[test]
fn both_modes_and_limits() -> Result<()> {
    let exe = executable();
    let artifact = fixture("CFJIT_SAMPLE");
    for mode in [WORKER, SANDBOX] {
        let call = |name, args: &[i64]| run_i64(&exe, &artifact, name, args, mode, 5000);
        assert_eq!(call("zero", &[])?, -9_000_000_001);
        assert_eq!(call("two", &[i64::MIN, 1])?, i64::MIN + 1);
        assert_eq!(call("eight", &DIGITS)?, 12_345_678);
        run_void(&exe, &artifact, "clear", &[], mode, 0)?;
        fails(call("two", &[1]), -2);
        fails(call("clear", &[]), -2);
        fails(run_void(&exe, &artifact, "zero", &[], mode, 5000), -2);
        assert_eq!(call("transform", &[-9])?, -44);
    }
    for heap_mb in [0, 4096] {
        let mode = Mode::Sandbox { heap_mb };
        run_void(&exe, &artifact, "clear", &[], mode, 2_147_483_647)?;
    }
    Ok(())
}

#[test]
fn sandbox_policy() -> Result<()> {
    let exe = executable();
    let importing = fixture("CFJIT_IMPORT");
    let sample = fixture("CFJIT_SAMPLE");
    let plugin = fixture("CFJIT_PLUGIN");
    fails(
        run_i64(&exe, &importing, "compute", &[1], SANDBOX, 5000),
        -8,
    );
    fails(run_i64(&exe, &plugin, "quit", &[0], SANDBOX, 5000), -4);
    let big = |heap_mb| run_i64(&exe, &sample, "big", &[], Mode::Sandbox { heap_mb }, 5000);
    fails(big(1), -5);
    assert_eq!(big(8)?, 7);
    Ok(())
}

#[test]
fn worker_failures_and_isolation() -> Result<()> {
    let exe = executable();
    let plugin = fixture("CFJIT_PLUGIN");
    fails(
        run_i64("/dev/null/cfjit", &plugin, "zero", &[], WORKER, 5000),
        -6,
    );
    for mode in [WORKER, SANDBOX] {
        fails(run_i64(&exe, b"bad", "zero", &[], mode, 5000), -3);
    }
    let call = |name, x| run_i64(&exe, &plugin, name, &[x], WORKER, 5000);
    fails(call("quit", 0), -4);
    // The fixture uses x86-64 syscall numbers on machine 62 and generic
    // Linux numbers on AArch64 and RV64. It only signals its own process.
    let machine = match env::consts::ARCH {
        "x86_64" => 62,
        "aarch64" => 183,
        "riscv64" => 243,
        arch => panic!("unsupported cfjit target {arch}"),
    };
    fails(call("stop_child", machine), -5);
    // The sandbox denies the getpid syscall, so the fixture returns 0.
    // A fallback to an ordinary worker would reproduce the signal above.
    assert_eq!(
        run_i64(&exe, &plugin, "stop_child", &[machine], SANDBOX, 5000)?,
        0
    );
    run_void(&exe, &plugin, "check_eight", &DIGITS, WORKER, 5000)?;
    assert_eq!(call("bump", -3)?, -3);
    assert_eq!(call("bump", 42)?, 42);
    Ok(())
}

#[test]
fn concurrent_processes() -> Result<()> {
    let exe = executable();
    let artifact = fixture("CFJIT_SAMPLE");
    thread::scope(|s| {
        let first = s.spawn(|| run_i64(&exe, &artifact, "two", &[40, 2], WORKER, 5000));
        let second = s.spawn(|| run_i64(&exe, &artifact, "two", &[3, -4], SANDBOX, 5000));
        assert_eq!(first.join().unwrap()?, 42);
        assert_eq!(second.join().unwrap()?, -1);
        Ok(())
    })
}
