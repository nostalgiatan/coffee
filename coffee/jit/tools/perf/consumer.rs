//! Trusted Coffee fixtures only. Build against each revision's own binding.
use cfjit::{Context, Mode, Result, run_i64};
use std::time::Instant;
use std::{env, fs};

extern "C" fn scale(x: i64) -> i64 {
    x * 3
}

fn main() -> Result<()> {
    let bin = env::args_os().nth(1).expect("cfjit path");
    let sample = fs::read("sample.cflib").unwrap();
    let imports = fs::read("first.cflib").unwrap();
    let fds = || fs::read_dir("/proc/self/fd").unwrap().count();
    let before = fds();
    let inputs: Vec<i64> = (-32768..32768).collect();
    // The fixture imports one synchronous unary callback. Both modules
    // use checked i64 entries and retain no pointers to the borrowed data.
    for i in 0..34 {
        let start = Instant::now();
        let owner = Context::owner_new()?;
        unsafe {
            owner.register("host_scale", scale as *mut std::ffi::c_void)?;
            owner.load(&imports)?;
            assert_eq!(owner.call_i64("compute", &[i])?, i * 3 + 1);
        }
        let loaded = start.elapsed();
        owner.close()?;
        let full = start.elapsed();
        if i >= 2 {
            println!("callback_setup {}", loaded.as_nanos());
            println!("callback_close {}", (full - loaded).as_nanos());
            println!("callback_cycle {}", full.as_nanos());
        }
    }
    let ctx = Context::owner_new()?;
    unsafe { ctx.load(&sample)? };
    for i in 0..34 {
        let start = Instant::now();
        for x in 0..4096 {
            assert_eq!(unsafe { ctx.call_i64("two", &[x, i])? }, x + i);
        }
        let call = start.elapsed();
        let start = Instant::now();
        let column = unsafe { ctx.map_i64("transform", &inputs, 1)? };
        let map = start.elapsed();
        assert_eq!(column.len(), inputs.len());
        for (&input, result) in inputs.iter().zip(column) {
            assert_eq!(result, input * 8 + 28);
        }
        if i >= 2 {
            println!("rust_call {}", call.as_nanos() as f64 / 4096.0);
            println!("rust_map_64k {}", map.as_nanos());
        }
    }
    ctx.close()?;
    for (name, mode) in [
        ("worker", Mode::Worker),
        ("sandbox", Mode::Sandbox { heap_mb: 64 }),
    ] {
        for i in 0..16 {
            let start = Instant::now();
            let out = run_i64(&bin, &sample, "two", &[i, 7], mode, 5000)?;
            let elapsed = start.elapsed();
            assert_eq!(out, i + 7);
            assert!(
                fs::read_to_string("/proc/thread-self/children")
                    .unwrap()
                    .trim()
                    .is_empty()
            );
            println!("{name} {}", elapsed.as_nanos());
        }
    }
    assert_eq!(fds(), before);
    Ok(())
}
