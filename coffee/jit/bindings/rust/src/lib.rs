//! Cross-platform bindings for libcfjit/cfjit.dll. Use [`run_i64`] or [`run_void`] to keep
//! loading and execution in a fresh process. Only [`Mode::Sandbox`] requests
//! sandbox policy. [`Context`] executes trusted code inside the host.

mod ffi;
mod scope;
pub use scope::Scope;

use std::ffi::{CStr, CString, c_char, c_void};
use std::mem::MaybeUninit;
#[cfg(all(unix, not(target_os = "macos")))]
use std::os::unix::ffi::OsStrExt;
use std::path::Path;
use std::sync::atomic::{AtomicI64, Ordering::Relaxed};
use std::{fmt, ptr};

#[derive(Debug)]
pub struct Error {
    /// Native failure status, including 0 for context exhaustion.
    pub code: i64,
    pub message: String,
}

impl Error {
    fn new(code: i64, message: impl Into<String>) -> Self {
        Self {
            code,
            message: message.into(),
        }
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "cfjit ({}): {}", self.code, self.message)
    }
}

impl std::error::Error for Error {}

pub type Result<T> = std::result::Result<T, Error>;

/// Runtime capability flags matching `CFJIT_CAP_*` in `cfjit.h`.
pub const CAP_THREADED: i64 = 1 << 0;
pub const CAP_OWNER: i64 = 1 << 1;
pub const CAP_SWAP: i64 = 1 << 2;
pub const CAP_WORKER: i64 = 1 << 3;
pub const CAP_SANDBOX: i64 = 1 << 4;
pub const CAP_FORK_ISOLATED: i64 = 1 << 5;
pub const CAP_ASYNC_JOBS: i64 = 1 << 6;
pub const CAP_SOURCE: i64 = 1 << 7;

/// Returns the capability bitmask reported by the linked `cfjit` library.
pub fn caps() -> i64 {
    unsafe { ffi::cfjit_caps() }
}

fn checked(invoke: impl FnOnce(*mut c_char, i64) -> i64) -> Result<i64> {
    let mut err = [0u8; 4096];
    let rc = invoke(err.as_mut_ptr().cast(), err.len() as i64);
    if rc < 0 {
        let end = err.iter().position(|&b| b == 0).unwrap_or(err.len());
        return Err(Error::new(rc, String::from_utf8_lossy(&err[..end])));
    }
    Ok(rc)
}

fn entry(name: &str) -> Result<CString> {
    CString::new(name).map_err(|_| Error::new(-1, "NUL in entry name"))
}

/// # Safety
/// Only for the synchronous checked entry and binding ABI. On every negative
/// status the callee must write a terminated diagnostic within the buffer.
/// Neither pointer may be retained after the call.
#[inline]
unsafe fn invoke_entry(
    name: &str,
    invoke: impl FnOnce(*const c_char, *mut c_char, i64) -> i64,
) -> Result<()> {
    let mut local = [0u8; 64];
    let owned;
    let ptr = if name.len() < local.len() {
        if name.as_bytes().contains(&0) {
            return Err(Error::new(-1, "NUL in entry name"));
        }
        local[..name.len()].copy_from_slice(name.as_bytes());
        local.as_ptr().cast()
    } else {
        owned = entry(name)?;
        owned.as_ptr()
    };
    unsafe { invoke_checked(|err, n| invoke(ptr, err, n)) }
}

/// # Safety
/// The callee must write a NUL-terminated diagnostic on every negative
/// return and must not retain the supplied pointer.
#[inline]
unsafe fn invoke_checked(invoke: impl FnOnce(*mut c_char, i64) -> i64) -> Result<()> {
    let mut err = [MaybeUninit::<u8>::uninit(); 4096];
    let rc = invoke(err.as_mut_ptr().cast(), err.len() as i64);
    if rc < 0 {
        // SAFETY: read only the initialized prefix through the first NUL.
        let msg = unsafe { CStr::from_ptr(err.as_ptr().cast()) };
        return Err(Error::new(rc, msg.to_string_lossy()));
    }
    Ok(())
}

/// A module belongs to its loading context. Copies do not extend its lifetime.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Module(i64);

/// An indexed runtime image. Share by reference or via `Arc`. Dropping
/// the last reference does not invalidate already loaded instances.
#[cfg(feature = "prepared")]
#[derive(Debug)]
pub struct Prepared(i64);

#[cfg(feature = "prepared")]
impl Prepared {
    /// Copy a trusted indexed runtime module into this library.
    ///
    /// # Safety
    /// Meet [`Context::load`]'s trust requirements for the module.
    pub unsafe fn new(data: &[u8]) -> Result<Self> {
        if caps() & CAP_OWNER == 0 {
            return Err(Error::new(-8, "managed owners unavailable"));
        }
        checked(|err, n| unsafe {
            ffi::cfjit_prepare(data.as_ptr().cast(), data.len() as i64, err, n)
        })
        .map(Self)
    }
}

#[cfg(feature = "prepared")]
impl Drop for Prepared {
    fn drop(&mut self) {
        // Each successful prepare creates a unique token. No public raw handle.
        let rc = unsafe { ffi::cfjit_prepared_release(self.0) };
        debug_assert_eq!(rc, 0);
    }
}

/// Share by reference or via `Arc`. Native reservations protect active calls.
/// The library never recycles handles, so even a racing close cannot redirect
/// an operation to a new context. Zero marks a successfully closed context.
pub struct Context(AtomicI64);

/// A checked integer entry tied to one module generation. Copies borrow
/// the context without keeping the module loaded. Rebind after replacement
/// or unload (-2). Explicit close makes subsequent calls fail with -1.
#[derive(Clone, Copy)]
pub struct BoundI64<'ctx> {
    context: &'ctx Context,
    entry: ffi::Binding,
}

impl fmt::Debug for BoundI64<'_> {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("BoundI64").finish_non_exhaustive()
    }
}

impl BoundI64<'_> {
    /// Call the selected generation with its checked arity.
    ///
    /// # Safety
    /// Meet [`Context::call_i64`]'s trust, argument and lifetime requirements.
    pub unsafe fn call(&self, args: &[i64]) -> Result<i64> {
        let mut out = 0;
        unsafe {
            invoke_checked(|err, n| {
                ffi::cfjit_call_bound_i64v(
                    self.context.handle(),
                    &self.entry,
                    args.as_ptr(),
                    args.len() as i64,
                    &mut out,
                    err,
                    n,
                )
            })?;
        }
        Ok(out)
    }

    /// Map one pure unary entry with a single reservation for the entire batch.
    ///
    /// # Safety
    /// Meet [`Context::map_i64`]'s requirements for all inputs.
    pub unsafe fn map(&self, inputs: &[i64], workers: i64) -> Result<Vec<i64>> {
        let mut outputs = Vec::with_capacity(inputs.len());
        unsafe {
            self.map_raw(inputs, outputs.as_mut_ptr(), workers)?;
            // Every element is initialized and all workers joined on success.
            outputs.set_len(inputs.len());
        }
        Ok(outputs)
    }

    /// Reuse an output slice of the same length. Failure leaves it unchanged.
    ///
    /// # Safety
    /// Meet [`Self::map`]'s requirements.
    pub unsafe fn map_into(&self, inputs: &[i64], outputs: &mut [i64], workers: i64) -> Result<()> {
        if inputs.len() != outputs.len() {
            return Err(Error::new(-1, "input and output lengths differ"));
        }
        unsafe { self.map_raw(inputs, outputs.as_mut_ptr(), workers) }
    }

    unsafe fn map_raw(&self, inputs: &[i64], outputs: *mut i64, workers: i64) -> Result<()> {
        unsafe {
            invoke_checked(|err, n| {
                ffi::cfjit_map_bound_i64(
                    self.context.handle(),
                    &self.entry,
                    inputs.as_ptr(),
                    inputs.len() as i64,
                    outputs,
                    workers,
                    err,
                    n,
                )
            })
        }
    }
}

impl Context {
    pub fn new() -> Result<Self> {
        Self::created(unsafe { ffi::cfjit_new() })
    }

    /// Create a managed context for [`Self::owner_replace`]. Checked calls pin
    /// their generation until return. Ordinary contexts cannot be converted.
    pub fn owner_new() -> Result<Self> {
        Self::created(unsafe { ffi::cfjit_owner_new() })
    }

    fn created(handle: i64) -> Result<Self> {
        match handle {
            0 => Err(Error::new(0, "context capacity or handles exhausted")),
            h => Ok(Self(AtomicI64::new(h))),
        }
    }

    fn handle(&self) -> i64 {
        self.0.load(Relaxed)
    }

    /// Close all modules. A busy context (-6) stays open for retry.
    pub fn close(&self) -> Result<()> {
        match unsafe { ffi::cfjit_close(self.handle()) } {
            0 => {
                self.0.store(0, Relaxed);
                Ok(())
            }
            -6 => Err(Error::new(-6, "context is busy")),
            rc => Err(Error::new(rc, "invalid or closed context")),
        }
    }

    /// Register a host callback pointer for module imports matching `name`.
    ///
    /// # Safety
    /// `func` must be a valid host function pointer with the exact C ABI expected
    /// by importing modules, must not panic/unwind across FFI, and must remain
    /// valid until this context is closed. Rejected in sandboxed workers.
    pub unsafe fn register(&self, name: &str, func: *mut c_void) -> Result<()> {
        let name = entry(name)?;
        match unsafe { ffi::cfjit_register(self.handle(), name.as_ptr(), func) } {
            0 => Ok(()),
            rc => Err(Error::new(rc, "failed to register host callback")),
        }
    }

    /// Same contract as [`Self::register`], with an additional host guarantee that
    /// `func` is thread-safe and reentrant (eligible for parallel `map_i64` calls).
    ///
    /// # Safety
    /// Meet [`Self::register`]'s requirements. `func` must be safe to call
    /// concurrently from multiple native threads and must not point into any JIT module.
    pub unsafe fn register_parallel(&self, name: &str, func: *mut c_void) -> Result<()> {
        let name = entry(name)?;
        match unsafe { ffi::cfjit_register_parallel(self.handle(), name.as_ptr(), func) } {
            0 => Ok(()),
            rc => Err(Error::new(rc, "failed to register parallel host callback")),
        }
    }

    /// Load a trusted module into this process.
    ///
    /// # Safety
    /// Trust the `.cflib` and any initializers as native code. Imports must match
    /// their providers' ABIs. Code must respect module and host lifetimes.
    /// In a managed context no module address may escape a checked call,
    /// including through an integer result.
    pub unsafe fn load(&self, data: &[u8]) -> Result<Module> {
        checked(|err, n| unsafe {
            ffi::cfjit_load(
                self.handle(),
                data.as_ptr().cast(),
                data.len() as i64,
                err,
                n,
            )
        })
        .map(Module)
    }

    /// Compile a trusted, self-contained unit. No filesystem imports or isolation.
    ///
    /// # Safety
    /// Trust the source as native code and meet [`Self::load`]'s requirements.
    #[cfg(feature = "source")]
    pub unsafe fn load_source(&self, source: &str) -> Result<Module> {
        if caps() & CAP_SOURCE == 0 {
            return Err(Error::new(-8, "source front end unavailable"));
        }
        checked(|err, n| unsafe {
            ffi::cfjit_load_source(
                self.handle(),
                source.as_ptr().cast(),
                source.len() as i64,
                err,
                n,
            )
        })
        .map(Module)
    }

    /// Load an independent instance into this managed owner.
    ///
    /// # Safety
    /// Meet [`Self::load`]'s requirements for the module and this context.
    #[cfg(feature = "prepared")]
    pub unsafe fn load_prepared(&self, prepared: &Prepared) -> Result<Module> {
        checked(|err, n| unsafe { ffi::cfjit_load_prepared(self.handle(), prepared.0, err, n) })
            .map(Module)
    }

    /// Retire `old` on success. Unload it separately to release its mapping.
    ///
    /// # Safety
    /// Meet [`Self::load`]'s requirements and preserve the ABI of rebound imports.
    pub unsafe fn replace(&self, old: Module, data: &[u8]) -> Result<Module> {
        checked(|err, n| unsafe {
            ffi::cfjit_replace(
                self.handle(),
                old.0,
                data.as_ptr().cast(),
                data.len() as i64,
                err,
                n,
            )
        })
        .map(Module)
    }

    /// Publish a replacement in a managed context without waiting for readers.
    /// The library frees the old mapping immediately if idle, or when its
    /// last checked call returns.
    /// Do not unload `old` on success. Failure leaves it unchanged.
    ///
    /// # Safety
    /// Meet [`Self::replace`]'s requirements. Both generations must tolerate
    /// overlapping execution. No module address may escape a checked call.
    pub unsafe fn owner_replace(&self, old: Module, data: &[u8]) -> Result<Module> {
        checked(|err, n| unsafe {
            ffi::cfjit_owner_replace(
                self.handle(),
                old.0,
                data.as_ptr().cast(),
                data.len() as i64,
                err,
                n,
            )
        })
        .map(Module)
    }

    /// Poll once for deferred reclamation. Reports -6 during publication or
    /// while retired calls remain, and -1 for ordinary or closed contexts.
    /// Live calls and modules retained by [`Self::replace`] do not affect the poll.
    pub fn owner_drain(&self) -> Result<()> {
        match unsafe { ffi::cfjit_owner_drain(self.handle()) } {
            0 => Ok(()),
            -6 => Err(Error::new(-6, "publication or reclamation pending")),
            rc => Err(Error::new(rc, "expected an open managed context")),
        }
    }

    /// Rebind and release the old module in one operation at an idle point.
    ///
    /// # Safety
    /// Meet [`Self::replace`]'s requirements. No address into the old module
    /// may remain in use after the swap.
    pub unsafe fn swap(&self, old: Module, data: &[u8]) -> Result<Module> {
        checked(|err, n| unsafe {
            ffi::cfjit_swap(
                self.handle(),
                old.0,
                data.as_ptr().cast(),
                data.len() as i64,
                err,
                n,
            )
        })
        .map(Module)
    }

    pub fn unload(&self, module: Module) -> Result<()> {
        match unsafe { ffi::cfjit_unload(self.handle(), module.0) } {
            0 => Ok(()),
            -2 => Err(Error::new(-2, "context busy or module still imported")),
            rc => Err(Error::new(rc, "invalid context or module")),
        }
    }

    /// Resolve a trusted integer entry with 0..8 integer arguments. The
    /// returned binding borrows this context and never retains the name.
    pub fn bind_i64(&self, name: &str, argc: usize) -> Result<BoundI64<'_>> {
        let mut entry = ffi::Binding { opaque: [0; 5] };
        // SAFETY: binding copies its metadata and returns synchronous diagnostics.
        unsafe {
            invoke_entry(name, |name, err, n| {
                ffi::cfjit_bind_i64(self.handle(), name, argc as i64, &mut entry, err, n)
            })?;
        }
        Ok(BoundI64 {
            context: self,
            entry,
        })
    }

    /// Call an entry after native signature checks.
    ///
    /// # Safety
    /// The resolved code must be trusted, memory-safe for these arguments
    /// and concurrent uses, and return normally without retaining pointers.
    /// Account for any concurrent replacement of the named entry. In a managed
    /// context, even an integer result must not carry a module address.
    pub unsafe fn call_i64(&self, name: &str, args: &[i64]) -> Result<i64> {
        let mut out = 0;
        // SAFETY: cfjit_call_i64v follows the synchronous diagnostic contract.
        unsafe {
            invoke_entry(name, |name, err, n| {
                ffi::cfjit_call_i64v(
                    self.handle(),
                    name,
                    args.as_ptr(),
                    args.len() as i64,
                    &mut out,
                    err,
                    n,
                )
            })?;
        }
        Ok(out)
    }

    /// Call a checked entry taking 0..4 `f64` arguments and returning `f64`.
    /// Requires the threaded runtime. Mixed and narrow signatures fail with -2.
    ///
    /// # Safety
    /// Meet [`Self::call_i64`]'s trust, argument and lifetime requirements.
    pub unsafe fn call_f64(&self, name: &str, args: &[f64]) -> Result<f64> {
        let mut out = 0.0;
        unsafe {
            invoke_entry(name, |name, err, n| {
                ffi::cfjit_call_f64v(
                    self.handle(),
                    name,
                    args.as_ptr(),
                    args.len() as i64,
                    &mut out,
                    err,
                    n,
                )
            })?;
        }
        Ok(out)
    }

    /// Call a checked void entry.
    ///
    /// # Safety
    /// See [`Self::call_i64`]. The same trust and thread-safety requirements apply.
    pub unsafe fn call_void(&self, name: &str, args: &[i64]) -> Result<()> {
        // SAFETY: cfjit_call_void follows the same contract as cfjit_call_i64v.
        unsafe {
            invoke_entry(name, |name, err, n| {
                ffi::cfjit_call_void(
                    self.handle(),
                    name,
                    args.as_ptr(),
                    args.len() as i64,
                    err,
                    n,
                )
            })
        }
    }

    /// Map a pure unary entry over nonempty inputs using 1 to 16 workers.
    ///
    /// # Safety
    /// Meet [`Self::call_i64`]'s requirements for every input. The entry must
    /// be pure and safe to run on multiple native threads.
    pub unsafe fn map_i64(&self, name: &str, inputs: &[i64], workers: i64) -> Result<Vec<i64>> {
        let name = entry(name)?;
        let mut outputs = Vec::with_capacity(inputs.len());
        checked(|err, n| unsafe {
            ffi::cfjit_map_i64(
                self.handle(),
                name.as_ptr(),
                inputs.as_ptr(),
                inputs.len() as i64,
                outputs.as_mut_ptr(),
                workers,
                err,
                n,
            )
        })?;
        // SAFETY: the synchronous map initializes every i64 on success and
        // joins all workers before returning. On error the length stays zero.
        unsafe { outputs.set_len(inputs.len()) };
        Ok(outputs)
    }
}

impl Drop for Context {
    fn drop(&mut self) {
        if *self.0.get_mut() != 0 {
            let _ = self.close();
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub enum Mode {
    /// Ordinary child with host permissions.
    Worker,
    /// Enforce sandbox policy, with a heap setting in 0..=4096 MB.
    Sandbox { heap_mb: i64 },
}

#[cfg(target_os = "macos")]
fn run(
    _exe: &Path,
    _data: &[u8],
    _name: &str,
    _args: &[i64],
    _mode: Mode,
    _timeout_ms: i64,
    _out: Option<&mut i64>,
) -> Result<()> {
    Err(Error::new(
        -8,
        "macOS binding: fresh-process execution unavailable",
    ))
}

#[cfg(not(target_os = "macos"))]
fn run(
    exe: &Path,
    data: &[u8],
    name: &str,
    args: &[i64],
    mode: Mode,
    timeout_ms: i64,
    out: Option<&mut i64>,
) -> Result<()> {
    #[cfg(unix)]
    let exe = CString::new(exe.as_os_str().as_bytes())
        .map_err(|_| Error::new(-1, "NUL in executable path"))?;
    #[cfg(not(unix))]
    let exe = CString::new(
        exe.to_str()
            .ok_or_else(|| Error::new(-1, "non-UTF-8 executable path"))?,
    )
    .map_err(|_| Error::new(-1, "NUL in executable path"))?;
    let name = entry(name)?;
    let (mode, heap_mb) = match mode {
        Mode::Worker => (0, 0),
        Mode::Sandbox { heap_mb } => (1, heap_mb),
    };
    // All inputs and the optional result live through this synchronous call.
    // The native API checks counts and limits before spawning and reaps the child.
    checked(|err, n| unsafe {
        ffi::cfjit_run(
            exe.as_ptr(),
            data.as_ptr().cast(),
            data.len() as i64,
            name.as_ptr(),
            args.as_ptr(),
            args.len() as i64,
            out.map_or(ptr::null_mut(), ptr::from_mut),
            mode,
            timeout_ms,
            heap_mb,
            err,
            n,
        )
    })?;
    Ok(())
}

/// Load a `.cflib` and return an integer in a new process. Use a trusted matching
/// executable. Timeout is 0 (unlimited) or 1..=2147483647 milliseconds.
pub fn run_i64(
    exe: impl AsRef<Path>,
    data: &[u8],
    name: &str,
    args: &[i64],
    mode: Mode,
    timeout_ms: i64,
) -> Result<i64> {
    let mut out = 0;
    run(
        exe.as_ref(),
        data,
        name,
        args,
        mode,
        timeout_ms,
        Some(&mut out),
    )?;
    Ok(out)
}

/// Like [`run_i64`] for an entry returning void.
pub fn run_void(
    exe: impl AsRef<Path>,
    data: &[u8],
    name: &str,
    args: &[i64],
    mode: Mode,
    timeout_ms: i64,
) -> Result<()> {
    run(exe.as_ref(), data, name, args, mode, timeout_ms, None)
}
