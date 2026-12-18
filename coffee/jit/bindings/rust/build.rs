use std::{env, path::PathBuf};

fn main() {
    println!("cargo:rerun-if-env-changed=CFJIT_LIB_DIR");
    let dir = PathBuf::from(env::var_os("CFJIT_LIB_DIR").expect("set CFJIT_LIB_DIR"))
        .canonicalize()
        .expect("cannot resolve CFJIT_LIB_DIR");
    let target_os = env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    let target_env = env::var("CARGO_CFG_TARGET_ENV").unwrap_or_default();

    println!("cargo:rustc-link-search=native={}", dir.display());
    if target_os == "windows" {
        let lib_file = if target_env == "gnu" {
            dir.join("libcfjit.dll.a")
        } else {
            dir.join("cfjit.lib")
        };
        assert!(lib_file.is_file(), "missing {}", lib_file.display());
        println!("cargo:rerun-if-changed={}", lib_file.display());
        println!("cargo:rustc-link-lib=dylib=cfjit");
    } else {
        let archive = dir.join("libcfjit.a");
        assert!(archive.is_file(), "missing {}", archive.display());
        println!("cargo:rerun-if-changed={}", archive.display());
        println!("cargo:rustc-link-lib=static=cfjit");
        println!("cargo:rustc-link-lib=pthread");
    }
}
