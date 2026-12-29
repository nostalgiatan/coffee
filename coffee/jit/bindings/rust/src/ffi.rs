// Cross-platform subset of jit/include/cfjit.h. Never export pointers to callers.
use std::ffi::{c_char, c_void};

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Binding {
    pub opaque: [i64; 5],
}

unsafe extern "C" {
    pub fn cfjit_with_scope(
        ctx: i64,
        generation: i64,
        name: *const c_char,
        signature: i64,
        callback: unsafe extern "C" fn(i64, *mut c_void),
        user: *mut c_void,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_scope_revoke(token: i64) -> i64;
    pub fn cfjit_scope_i64v(token: i64, args: *const i64, argc: i64, out: *mut i64) -> i64;
    pub fn cfjit_scope_f64v(token: i64, args: *const f64, argc: i64, out: *mut f64) -> i64;
    pub fn cfjit_direct_i64_0(token: i64, out: *mut i64) -> i64;
    pub fn cfjit_direct_i64_1(token: i64, a: i64, out: *mut i64) -> i64;
    pub fn cfjit_direct_i64_2(token: i64, a: i64, b: i64, out: *mut i64) -> i64;
    pub fn cfjit_direct_f64_0(token: i64, out: *mut f64) -> i64;
    pub fn cfjit_direct_f64_1(token: i64, a: f64, out: *mut f64) -> i64;
    pub fn cfjit_direct_f64_2(token: i64, a: f64, b: f64, out: *mut f64) -> i64;
    pub fn cfjit_scope_batch_i64(
        token: i64,
        args: *const i64,
        argc: i64,
        rows: i64,
        out: *mut i64,
    ) -> i64;
    pub fn cfjit_scope_batch_f64(
        token: i64,
        args: *const f64,
        argc: i64,
        rows: i64,
        out: *mut f64,
    ) -> i64;
    pub fn cfjit_caps() -> i64;
    #[cfg(feature = "source")]
    pub fn cfjit_load_source(
        ctx: i64,
        source: *const c_void,
        len: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    #[cfg(feature = "prepared")]
    pub fn cfjit_prepare(data: *const c_void, len: i64, err: *mut c_char, errn: i64) -> i64;
    #[cfg(feature = "prepared")]
    pub fn cfjit_load_prepared(ctx: i64, key: i64, err: *mut c_char, errn: i64) -> i64;
    #[cfg(feature = "prepared")]
    pub fn cfjit_prepared_release(key: i64) -> i64;
    pub fn cfjit_new() -> i64;
    pub fn cfjit_owner_new() -> i64;
    pub fn cfjit_owner_replace(
        ctx: i64,
        module: i64,
        data: *const c_void,
        n: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_owner_drain(ctx: i64) -> i64;
    pub fn cfjit_close(ctx: i64) -> i64;
    pub fn cfjit_register(ctx: i64, name: *const c_char, func: *mut c_void) -> i64;
    pub fn cfjit_register_parallel(ctx: i64, name: *const c_char, func: *mut c_void) -> i64;
    pub fn cfjit_load(ctx: i64, data: *const c_void, n: i64, err: *mut c_char, errn: i64) -> i64;
    pub fn cfjit_replace(
        ctx: i64,
        module: i64,
        data: *const c_void,
        n: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_swap(
        ctx: i64,
        module: i64,
        data: *const c_void,
        n: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_unload(ctx: i64, module: i64) -> i64;
    pub fn cfjit_call_i64v(
        ctx: i64,
        name: *const c_char,
        args: *const i64,
        argc: i64,
        out: *mut i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_call_f64v(
        ctx: i64,
        name: *const c_char,
        args: *const f64,
        argc: i64,
        out: *mut f64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_call_void(
        ctx: i64,
        name: *const c_char,
        args: *const i64,
        argc: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_bind_i64(
        ctx: i64,
        name: *const c_char,
        argc: i64,
        out: *mut Binding,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_call_bound_i64v(
        ctx: i64,
        entry: *const Binding,
        args: *const i64,
        argc: i64,
        out: *mut i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_map_bound_i64(
        ctx: i64,
        entry: *const Binding,
        inputs: *const i64,
        n: i64,
        outputs: *mut i64,
        workers: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_map_i64(
        ctx: i64,
        name: *const c_char,
        inputs: *const i64,
        n: i64,
        outputs: *mut i64,
        workers: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
    pub fn cfjit_run(
        exe: *const c_char,
        data: *const c_void,
        n: i64,
        name: *const c_char,
        args: *const i64,
        argc: i64,
        out: *mut i64,
        mode: i64,
        timeout_ms: i64,
        heap_mb: i64,
        err: *mut c_char,
        errn: i64,
    ) -> i64;
}
