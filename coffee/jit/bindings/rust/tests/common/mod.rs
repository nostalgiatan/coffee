use std::{env, fmt::Debug, fs};

pub fn fixture(var: &str) -> Vec<u8> {
    let path = env::var_os(var).unwrap_or_else(|| panic!("set {var}"));
    fs::read(&path).unwrap_or_else(|e| panic!("cannot read {path:?}: {e}"))
}

pub fn fails<T: Debug>(result: cfjit::Result<T>, code: i64) {
    let err = result.unwrap_err();
    assert_eq!(err.code, code, "{err}");
    assert!(!err.message.is_empty(), "missing diagnostic for {code}");
}

pub const DIGITS: [i64; 8] = [1, 2, 3, 4, 5, 6, 7, 8];
