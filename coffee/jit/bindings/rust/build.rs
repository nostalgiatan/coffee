use std::{env, path::PathBuf};

fn main() {
    println!("cargo:rerun-if-env-changed=CFJIT_LIB_DIR");
    let dir = PathBuf::from(env::var_os("CFJIT_LIB_DIR").expect("set CFJIT_LIB_DIR"))
        .canonicalize()
        .expect("cannot resolve CFJIT_LIB_DIR");
    let archive = dir.join("libcfjit.a");
    assert!(archive.is_file(), "missing {}", archive.display());
    println!("cargo:rerun-if-changed={}", archive.display());
    println!("cargo:rustc-link-search=native={}", dir.display());
    println!("cargo:rustc-link-lib=static=cfjit");
    println!("cargo:rustc-link-lib=pthread");
}
