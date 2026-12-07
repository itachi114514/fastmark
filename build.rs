use std::{collections::BTreeSet, env, fs, path::Path, path::PathBuf, process::Command};

fn run(command: &mut Command) {
    assert!(
        command
            .status()
            .expect("CMake and a C++ compiler are required")
            .success(),
        "failed to build the KDE frontend"
    );
}
fn main() {
    for dir in ["assets", "native"] {
        println!("cargo:rerun-if-changed={dir}");
    }
    println!("cargo:rerun-if-env-changed=CMAKE_PREFIX_PATH");
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let os = env::var("CARGO_CFG_TARGET_OS").unwrap();
    let mut configure = Command::new("cmake");
    if os == "windows" {
        assert_eq!(
            env::var("CARGO_CFG_TARGET_ENV").as_deref(),
            Ok("gnu"),
            "Build Fastmark in the MSYS2 UCRT64 environment with its Rust toolchain"
        );
        configure.args(["-G", "Ninja"]);
    }
    run(configure
        .arg("-S")
        .arg("native")
        .arg("-B")
        .arg(&out)
        .arg("-DCMAKE_BUILD_TYPE=Release"));
    run(Command::new("cmake")
        .arg("--build")
        .arg(&out)
        .args(["--parallel", "3"]));
    println!("cargo:rustc-link-search=native={}", out.display());
    println!("cargo:rustc-link-lib=static=fastmark_kde");
    let libraries = fs::read_to_string(out.join("qt-libraries.txt")).unwrap();
    match os.as_str() {
        "windows" => {
            for library in libraries.lines() {
                println!("cargo:rustc-link-arg={library}");
            }
            println!("cargo:rustc-link-lib=dylib=stdc++");
        }
        "macos" => link_macos(&libraries),
        _ => link_linux(&libraries),
    }
}

fn link_macos(libraries: &str) {
    let mut library_dirs = BTreeSet::new();
    for library in libraries.lines() {
        // CMake exports both framework binaries and stand-alone dylibs.
        let path = Path::new(library);
        let dir = path
            .ancestors()
            .find(|ancestor| ancestor.extension().is_some_and(|ext| ext == "framework"))
            .unwrap_or(path)
            .parent()
            .unwrap();
        library_dirs.insert(dir);
        println!("cargo:rustc-link-arg={library}");
    }
    for dir in library_dirs {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{}", dir.display());
    }
    println!("cargo:rustc-link-lib=dylib=c++");
    println!("cargo:rustc-link-lib=framework=AppKit");
}

fn link_linux(libraries: &str) {
    for path in libraries.lines() {
        let lib = Path::new(path);
        println!(
            "cargo:rustc-link-search=native={}",
            lib.parent().unwrap().display()
        );
        let name = lib
            .file_name()
            .unwrap()
            .to_str()
            .unwrap()
            .trim_start_matches("lib")
            .split(".so")
            .next()
            .unwrap();
        println!("cargo:rustc-link-lib=dylib={name}");
    }
    println!("cargo:rustc-link-lib=dylib=stdc++");
}
