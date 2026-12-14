mod common;

use cfjit::{Context, Mode, Result, run_i64, run_void};
use common::{DIGITS, fails, fixture};
use std::{env, fs};

// Keep this in its own test executable. The context pool and descriptor
// table are process-wide and other concurrent tests would affect counts.
#[test]
fn release_resources() -> Result<()> {
    let mut contexts = (0..16)
        .map(|_| Context::new())
        .collect::<Result<Vec<_>>>()?;
    let err = Context::new().err().expect("expected context exhaustion");
    assert_eq!(err.code, 0);
    let err = Context::owner_new().err().expect("owners share the pool");
    assert_eq!(err.code, 0);
    contexts[0].close()?;
    drop(Context::owner_new()?); // Drop must return the only free slot.
    contexts[0] = Context::new()?;
    drop(contexts);
    let pool = (0..16)
        .map(|_| Context::new())
        .collect::<Result<Vec<_>>>()?;
    drop(pool);

    let exe = env::var_os("CFJIT_BIN").expect("set CFJIT_BIN");
    let artifact = fixture("CFJIT_SAMPLE");
    let fd_count = || fs::read_dir("/proc/self/fd").unwrap().count();
    let before = fd_count();
    for mode in [Mode::Worker, Mode::Sandbox { heap_mb: 64 }] {
        fails(run_void(&exe, &artifact, "spin", &[], mode, 150), -7);
        assert_eq!(fd_count(), before);
        assert_eq!(
            run_i64(&exe, &artifact, "eight", &DIGITS, mode, 5000)?,
            12_345_678
        );
        assert_eq!(fd_count(), before);
    }
    Ok(())
}
