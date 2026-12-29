//! Run on a matching threaded SDK with the corresponding Cargo features.
#[cfg(feature = "source")]
#[test]
fn source_preserves_loaded_entry_on_error() -> cfjit::Result<()> {
    assert_ne!(cfjit::caps() & cfjit::CAP_SOURCE, 0);
    for ctx in [cfjit::Context::new()?, cfjit::Context::owner_new()?] {
        unsafe {
            ctx.load_source("c def twice(x: int) -> int: return x * 2\n")?;
            assert_eq!(ctx.load_source("?").unwrap_err().code, -101);
            assert_eq!(ctx.call_i64("twice", &[-21])?, -42);
        }
        ctx.close()?;
    }
    Ok(())
}

#[cfg(feature = "prepared")]
#[test]
fn prepared_lifetime() -> cfjit::Result<()> {
    use cfjit::{Context, Prepared};
    assert_eq!(unsafe { Prepared::new(b"bad") }.unwrap_err().code, -1);
    if let Some(path) = std::env::var_os("CFJIT_DEMAND_512") {
        let data = std::fs::read(path).unwrap();
        let a = Context::owner_new()?;
        let b = Context::owner_new()?;
        unsafe {
            let image = Prepared::new(&data)?;
            a.load_prepared(&image)?;
            b.load_prepared(&image)?;
            drop(image);
            assert_eq!(a.call_i64("demand_entry_00000", &[-13])?, -90);
            assert_eq!(b.call_i64("demand_entry_00511", &[-13])?, 421);
        }
    }
    Ok(())
}
