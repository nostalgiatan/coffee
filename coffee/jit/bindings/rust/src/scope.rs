use super::{Context, Error, Module, Result, ffi, invoke_entry};
use std::ffi::c_void;
use std::marker::PhantomData;
use std::panic::{self, AssertUnwindSafe};
use std::rc::Rc;

/// A checked entry pinned for the duration of one synchronous callback.
/// The lifetime prevents escape and the scope cannot cross threads.
///
/// ```compile_fail
/// fn escape(ctx: &cfjit::Context) {
///     let _ = ctx.with_i64::<1, _>(None, "transform", |entry| entry);
/// }
/// ```
///
/// ```compile_fail
/// fn escape(ctx: &cfjit::Context) {
///     let _ = ctx.with_i64::<2, _>(None, "sum", |f| unsafe { f.callable() });
/// }
/// ```
///
/// ```compile_fail
/// fn cross_thread(entry: &cfjit::Scope<'_, i64, 2>) {
///     let add = unsafe { entry.callable() };
///     std::thread::scope(|s| { s.spawn(move || add(1, 2)); });
/// }
/// ```
///
/// ```compile_fail
/// fn escape(ctx: &cfjit::Context) {
///     let _ = ctx.with_i64::<2, _>(None, "sum", |f| unsafe { f.direct_callable() });
/// }
/// ```
pub struct Scope<'scope, T, const N: usize> {
    token: i64,
    lifetime: PhantomData<(&'scope mut T, Rc<()>)>,
}

impl<T, const N: usize> Scope<'_, T, N> {
    /// Reject further calls now. The pin is released at callback return.
    pub fn revoke(self) -> Result<()> {
        status(unsafe { ffi::cfjit_scope_revoke(self.token) })
    }
}

fn status(rc: i64) -> Result<()> {
    match rc {
        0 => Ok(()),
        -1 => Err(Error::new(rc, "invalid scope arguments")),
        -2 => Err(Error::new(rc, "inactive or incompatible scope")),
        -6 => Err(Error::new(rc, "scope is already executing")),
        _ => Err(Error::new(rc, "scope unavailable")),
    }
}

struct Invocation<F, R> {
    body: Option<F>,
    result: Option<std::thread::Result<R>>,
}

unsafe extern "C" fn invoke<T, const N: usize, F, R>(token: i64, user: *mut c_void)
where
    F: for<'s> FnOnce(Scope<'s, T, N>) -> R,
{
    // The host invokes exactly once synchronously. Catch unwinding here so
    // the native frame and generation pin are always released first.
    let state = unsafe { &mut *user.cast::<Invocation<F, R>>() };
    state.result = Some(panic::catch_unwind(AssertUnwindSafe(|| {
        state.body.take().expect("scope invoked twice")(Scope {
            token,
            lifetime: PhantomData,
        })
    })));
}

impl Context {
    fn with_scope<T, const N: usize, R, F>(
        &self,
        module: Option<Module>,
        name: &str,
        kind: i64,
        body: F,
    ) -> Result<R>
    where
        F: for<'s> FnOnce(Scope<'s, T, N>) -> R,
    {
        if N > if kind == 1 { 8 } else { 4 } {
            return Err(Error::new(-1, "invalid scope arity"));
        }
        let mut state = Invocation {
            body: Some(body),
            result: None::<std::thread::Result<R>>,
        };
        unsafe {
            invoke_entry(name, |key, err, n| {
                ffi::cfjit_with_scope(
                    self.handle(),
                    module.map_or(0, |m| m.0),
                    key,
                    (kind << 8) | N as i64,
                    invoke::<T, N, F, R>,
                    (&mut state as *mut Invocation<F, R>).cast(),
                    err,
                    n,
                )
            })?;
        }
        match state.result.expect("missing scope callback") {
            Ok(value) => Ok(value),
            Err(payload) => panic::resume_unwind(payload),
        }
    }
}

macro_rules! scoped_entry {
    ($ty:ty, $kind:literal, $open:ident, $call:ident, $batch:ident) => {
        impl Context {
            /// Pin a checked entry for one closure. Pass a module to require a
            /// specific generation, or None to select the current definition.
            pub fn $open<const N: usize, R>(
                &self,
                module: Option<Module>,
                name: &str,
                body: impl for<'s> FnOnce(Scope<'s, $ty, N>) -> R,
            ) -> Result<R> {
                self.with_scope::<$ty, N, R, _>(module, name, $kind, body)
            }
        }

        impl<const N: usize> Scope<'_, $ty, N> {
            /// Call the pinned version once.
            ///
            /// # Safety
            /// The guest must be trusted, memory safe for these arguments
            /// and concurrent use, and return normally without escaping addresses.
            #[inline]
            pub unsafe fn call(&self, args: &[$ty; N]) -> Result<$ty> {
                let mut out = <$ty>::default();
                status(unsafe { ffi::$call(self.token, args.as_ptr(), N as i64, &mut out) })?;
                Ok(out)
            }

            /// Execute one call per row. Output length must match input length.
            ///
            /// # Safety
            /// Meet [`Self::call`]'s requirements for every row.
            pub unsafe fn batch_into(&self, args: &[[$ty; N]], out: &mut [$ty]) -> Result<()> {
                if args.len() != out.len() || out.is_empty() {
                    return Err(Error::new(-1, "expected matching nonempty slices"));
                }
                status(unsafe {
                    ffi::$batch(
                        self.token,
                        args.as_ptr().cast(),
                        N as i64,
                        out.len() as i64,
                        out.as_mut_ptr(),
                    )
                })
            }
        }
    };
}

scoped_entry!(i64, 1, with_i64, cfjit_scope_i64v, cfjit_scope_batch_i64);
scoped_entry!(f64, 2, with_f64, cfjit_scope_f64v, cfjit_scope_batch_f64);

// Expose only supported signatures. Arity and element type are part of
// the scope type, so a mismatched call is rejected at compile time.
macro_rules! scalar_args {
    (@ty $arg:ident $ty:ty) => { $ty };
    ($ty:ty, $n:literal $(, $arg:ident)*) => {
        impl Scope<'_, $ty, $n> {
            /// Invoke the pinned function with positional arguments.
            ///
            /// # Safety
            /// The requirements of [`Self::call`] apply to these arguments.
            #[inline]
            #[allow(clippy::too_many_arguments)]
            pub unsafe fn invoke(&self $(, $arg: $ty)*) -> Result<$ty> {
                unsafe { self.call(&[$($arg),*]) }
            }

            /// Borrow a positional Rust function for the active scope. The
            /// closure allocates nothing and can be passed to generic host code.
            ///
            /// # Safety
            /// The guest and its imports must satisfy [`Self::call`] for
            /// **every** input the closure can receive, even via safe callers.
            /// Use [`Self::invoke`] to validate each argument separately.
            #[inline]
            pub unsafe fn callable(&self)
                -> impl Fn($(scalar_args!(@ty $arg $ty)),*) -> Result<$ty> + '_
            {
                move |$($arg),*| unsafe { self.invoke($($arg),*) }
            }
        }
    };
}

scalar_args!(i64, 0);
scalar_args!(i64, 1, a);
scalar_args!(i64, 2, a, b);
scalar_args!(i64, 3, a, b, c);
scalar_args!(i64, 4, a, b, c, d);
scalar_args!(i64, 5, a, b, c, d, e);
scalar_args!(i64, 6, a, b, c, d, e, f);
scalar_args!(i64, 7, a, b, c, d, e, f, g);
scalar_args!(i64, 8, a, b, c, d, e, f, g, h);
scalar_args!(f64, 0);
scalar_args!(f64, 1, a);
scalar_args!(f64, 2, a, b);
scalar_args!(f64, 3, a, b, c);
scalar_args!(f64, 4, a, b, c, d);

// Distinct methods keep the existing vector ABI available for older runtimes.
macro_rules! direct_args {
    ($ty:ty, $n:literal, $gate:ident $(, $arg:ident)*) => {
        impl Scope<'_, $ty, $n> {
            /// Call a fixed-prototype entry without building an argument array.
            ///
            /// # Safety
            /// All requirements of [`Self::call`] apply.
            #[inline]
            pub unsafe fn direct(&self $(, $arg: $ty)*) -> Result<$ty> {
                let mut out = <$ty>::default();
                status(unsafe { ffi::$gate(self.token, $($arg,)* &mut out) })?;
                Ok(out)
            }

            /// Borrow the fixed-prototype call for use by generic host code.
            ///
            /// # Safety
            /// The guest must satisfy [`Self::call`] for every possible input.
            #[inline]
            pub unsafe fn direct_callable(&self)
                -> impl Fn($(scalar_args!(@ty $arg $ty)),*) -> Result<$ty> + '_
            {
                move |$($arg),*| unsafe { self.direct($($arg),*) }
            }
        }
    };
}

direct_args!(i64, 0, cfjit_direct_i64_0);
direct_args!(i64, 1, cfjit_direct_i64_1, a);
direct_args!(i64, 2, cfjit_direct_i64_2, a, b);
direct_args!(f64, 0, cfjit_direct_f64_0);
direct_args!(f64, 1, cfjit_direct_f64_1, a);
direct_args!(f64, 2, cfjit_direct_f64_2, a, b);
