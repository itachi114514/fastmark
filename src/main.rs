mod bridge;
mod document;
mod language;
mod markdown;

use std::{
    ffi::{CString, c_char},
    process::ExitCode,
};
unsafe extern "C" {
    fn fastmark_kde_run(
        program: *mut c_char,
        file: *const c_char,
        software: bool,
        no_plugins: bool,
    ) -> i32;
}

fn main() -> ExitCode {
    let mut path = None;
    let mut literal = false;
    let mut software = false;
    let mut no_plugins = false;
    let usage = language::message(
        "Usage: fastmark [--software-rendering] [--no-plugins] [--] [file.md]\n       fastmark --help | --version",
        "用法: fastmark [--software-rendering] [--no-plugins] [--] [文件.md]\n       fastmark --help | --version",
    );
    for arg in std::env::args_os().skip(1) {
        if !literal && arg == "--" {
            literal = true;
            continue;
        }
        if !literal && arg == "--software-rendering" {
            software = true;
            continue;
        }
        if !literal && arg == "--no-plugins" {
            no_plugins = true;
            continue;
        }
        if !literal && (arg == "-h" || arg == "--help") {
            let description = language::message(
                "Fastmark — KDE Markdown editor",
                "Fastmark — KDE Markdown 编辑器",
            );
            println!("{description}\n{usage}");
            return ExitCode::SUCCESS;
        }
        if !literal && (arg == "-V" || arg == "--version") {
            println!("fastmark {}", env!("CARGO_PKG_VERSION"));
            return ExitCode::SUCCESS;
        }
        if (!literal && arg.as_encoded_bytes().starts_with(b"-")) || path.is_some() {
            eprintln!("{usage}");
            return ExitCode::FAILURE;
        }
        #[cfg(windows)]
        if arg.to_str().is_none() {
            eprintln!(
                "{}",
                language::message(
                    "Invalid Unicode file name.",
                    "文件名包含无效的 Unicode 字符。"
                )
            );
            return ExitCode::FAILURE;
        }
        path = Some(CString::new(arg.as_encoded_bytes()).unwrap());
    }
    let mut program = CString::new(
        std::env::args_os()
            .next()
            .unwrap_or_default()
            .as_encoded_bytes(),
    )
    .unwrap()
    .into_bytes_with_nul();
    let code = unsafe {
        fastmark_kde_run(
            program.as_mut_ptr().cast(),
            path.as_ref().map_or(std::ptr::null(), |p| p.as_ptr()),
            software,
            no_plugins,
        )
    };
    ExitCode::from(code as u8)
}

#[cfg(test)]
mod ui_test;
