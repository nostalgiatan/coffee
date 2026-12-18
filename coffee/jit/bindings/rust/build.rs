use std::{env, path::PathBuf};

fn main() {
    let target = env::var("TARGET").unwrap_or_default();
    let target_key = if target.is_empty() {
        None
    } else {
        Some(format!(
            "CFJIT_LIB_DIR_{}",
            target.to_ascii_uppercase().replace('-', "_")
        ))
    };

    if let Some(ref key) = target_key {
        println!("cargo:rerun-if-env-changed={key}");
    }
    println!("cargo:rerun-if-env-changed=CFJIT_LIB_DIR");

    let raw_dir = target_key
        .as_deref()
        .and_then(|key| env::var_os(key))
        .or_else(|| env::var_os("CFJIT_LIB_DIR"))
        .unwrap_or_else(|| match target_key {
            Some(ref key) => panic!("set {key} or CFJIT_LIB_DIR"),
            None => panic!("set CFJIT_LIB_DIR"),
        });

    let dir = PathBuf::from(raw_dir)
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
