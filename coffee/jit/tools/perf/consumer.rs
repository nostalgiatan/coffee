//! Trusted Coffee fixtures only. Build against each revision's own binding.
use cfjit::{Context, Mode, Result, run_i64};
use std::time::Instant;
use std::{env, fs};

extern "C" fn scale(x: i64) -> i64 {
    x * 3
}

// Linux/glibc mallinfo2. Run diagnostics in a separate process so the
// allocator walk never contributes to a benchmark interval.
#[repr(C)]
struct Heap {
    arena: usize,
    ordblks: usize,
    smblks: usize,
    hblks: usize,
    hblkhd: usize,
    usmblks: usize,
    fsmblks: usize,
    uordblks: usize,
    fordblks: usize,
    keepcost: usize,
}
unsafe extern "C" {
    fn mallinfo2() -> Heap;
}

fn fixture(name: &str) -> Vec<u8> {
    let executable = env::current_exe().unwrap();
    fs::read(executable.with_file_name(name)).unwrap()
}

fn wide_module(trace: bool) -> Result<()> {
    let image = fixture("wide.cflib");
    let mut corrupt = image.clone();
    *corrupt.last_mut().unwrap() ^= 1;
    let ctx = Context::owner_new()?;
    // Rejection must leave the same owner usable.
    assert_eq!(unsafe { ctx.load(&corrupt) }.unwrap_err().code, -1);
    unsafe { ctx.load(&image)? };
    ctx.close()?;
    if trace {
        println!("round,arena_pre,arena_post,used_pre,used_post,top_pre,top_post,close_ns");
    }
    let rounds = if trace { 544 } else { 14 };
    for round in 0..rounds {
        let ctx = Context::owner_new()?;
        let start = Instant::now();
        unsafe { ctx.load(&image)? };
        let loaded = start.elapsed();
        for i in 0..128 {
            let name = format!("export_with_a_common_prefix_for_lookup_{i}");
            assert_eq!(unsafe { ctx.call_i64(&name, &[round])? }, round + i);
        }
        let before = trace.then(|| unsafe { mallinfo2() });
        let start = Instant::now();
        ctx.close()?;
        let closed = start.elapsed();
        if let Some(a) = before {
            let b = unsafe { mallinfo2() };
            println!(
                "{round},{},{},{},{},{},{},{}",
                a.arena,
                b.arena,
                a.uordblks,
                b.uordblks,
                a.keepcost,
                b.keepcost,
                closed.as_nanos()
            );
            continue;
        }
        if round >= 2 {
            println!("wide_load {}", loaded.as_nanos());
            println!("wide_close {}", closed.as_nanos());
            println!("wide_load_close {}", (loaded + closed).as_nanos());
        }
    }
    Ok(())
}

// Keep this in a separate process. A worker can change the cost of
// synchronization in the host even after the thread has been joined.
fn trace_thread() -> Result<()> {
    let sample = fixture("sample.cflib");
    let ctx = Context::owner_new()?;
    unsafe { ctx.load(&sample)? };
    println!("phase,round,ns_per_call");
    for phase in ["fresh", "joined", "repeat"] {
        if phase == "joined" {
            std::thread::spawn(|| {}).join().unwrap();
        }
        for i in 0..34 {
            let start = Instant::now();
            for x in 0..4096 {
                assert_eq!(unsafe { ctx.call_i64("two", &[x, i])? }, x + i);
            }
            let ns = start.elapsed().as_nanos() as f64 / 4096.0;
            if i >= 2 {
                println!("{phase},{i},{ns}");
            }
        }
    }
    ctx.close()
}

fn main() -> Result<()> {
    let bin = env::args_os().nth(1).expect("cfjit path");
    if bin == "--trace-thread" {
        return trace_thread();
    }
    if bin == "--trace-wide" {
        return wide_module(true);
    }
    let sample = fixture("sample.cflib");
    let imports = fixture("first.cflib");
    let fds = || fs::read_dir("/proc/self/fd").unwrap().count();
    let before = fds();
    wide_module(false)?;
    let payload = fixture("payload.cflib");
    for i in 0..14 {
        let ctx = Context::owner_new()?;
        let start = Instant::now();
        unsafe { ctx.load(&payload)? };
        let elapsed = start.elapsed();
        for index in [0, 32768 + i, 65535] {
            assert_eq!(unsafe { ctx.call_i64("probe", &[index])? }, 97 + index % 16);
        }
        ctx.close()?;
        if i >= 2 {
            println!("payload_load {}", elapsed.as_nanos());
        }
    }
    let inputs: Vec<i64> = (-32768..32768).collect();
    // The fixture imports one synchronous unary callback. Both modules
    // use checked i64 entries and retain no pointers to the borrowed data.
    for i in 0..34 {
        let callback_ns;
        let start = Instant::now();
        let owner = Context::owner_new()?;
        unsafe {
            owner.register("host_scale", scale as *mut std::ffi::c_void)?;
            owner.load(&imports)?;
            let ready = Instant::now();
            assert_eq!(owner.call_i64("compute", &[i])?, i * 3 + 1);
            callback_ns = ready.elapsed().as_nanos();
        }
        let loaded = start.elapsed();
        owner.close()?;
        let full = start.elapsed();
        if i >= 2 {
            println!("rust_first_callback {callback_ns}");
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
    let callback = Context::owner_new()?;
    unsafe {
        callback.register("host_scale", scale as *mut std::ffi::c_void)?;
        callback.load(&imports)?;
        assert_eq!(callback.call_i64("compute", &[2])?, 7);
        for _ in 0..32 {
            let start = Instant::now();
            for x in 0..4096 {
                assert_eq!(callback.call_i64("compute", &[x])?, x * 3 + 1);
            }
            println!(
                "rust_callback_hot {}",
                start.elapsed().as_nanos() as f64 / 4096.0
            );
        }
    }
    callback.close()?;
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
