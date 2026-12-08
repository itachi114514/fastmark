use std::{
    ffi::{CString, c_char, c_int},
    path::Path,
    process::Command,
};

unsafe extern "C" {
    fn fastmark_kde_test(
        software: bool,
        long_example: *const c_char,
        plugins: *const c_char,
    ) -> c_int;
}

#[test]
#[ignore = "requires a graphical display"]
fn edit_scroll_and_preview() {
    let examples = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples");
    let build = Path::new(env!("OUT_DIR")).join("example-plugins");
    let packages = build.join("packages");
    let mut configure = Command::new("cmake");
    if cfg!(windows) {
        configure.args(["-G", "Ninja"]);
    }
    for command in [
        configure
            .arg("-S")
            .arg(examples.join("plugins/markdown-tools"))
            .arg("-B")
            .arg(&build)
            .arg("-DCMAKE_BUILD_TYPE=Release"),
        Command::new("cmake")
            .arg("--build")
            .arg(&build)
            .args(["--config", "Release"]),
        Command::new("cmake")
            .arg("--install")
            .arg(&build)
            .args(["--config", "Release", "--prefix"])
            .arg(&packages),
    ] {
        assert!(command.status().unwrap().success(), "build example plugin");
    }
    let software = std::env::var_os("FASTMARK_TEST_SOFTWARE").is_some();
    let example = CString::new(examples.join("长文综合测试.md").to_str().unwrap()).unwrap();
    let packages = CString::new(packages.to_str().unwrap()).unwrap();
    assert_eq!(
        unsafe { fastmark_kde_test(software, example.as_ptr(), packages.as_ptr()) },
        0
    );
}
