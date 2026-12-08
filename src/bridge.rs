use crate::{
    document::Document,
    language::file_error,
    markdown::{self, Rendered},
};
use std::{
    ffi::{CStr, CString, c_char},
    path::Path,
    slice,
};

fn owned(text: String) -> *mut c_char {
    CString::new(text).unwrap().into_raw()
}
unsafe fn path<'a>(p: *const c_char) -> &'a Path {
    let name = unsafe { CStr::from_ptr(p) };
    #[cfg(unix)]
    {
        use std::os::unix::ffi::OsStrExt;
        Path::new(std::ffi::OsStr::from_bytes(name.to_bytes()))
    }
    #[cfg(windows)]
    {
        // The Qt frontend explicitly encodes Windows paths as UTF-8.
        Path::new(name.to_str().unwrap())
    }
}
unsafe fn utf8<'a>(p: *const c_char, len: usize) -> &'a str {
    // QByteArray inputs here are built with QString::toUtf8().
    unsafe { std::str::from_utf8_unchecked(slice::from_raw_parts(p.cast(), len)) }
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_document_new() -> *mut Document {
    Box::into_raw(Box::default())
}
#[unsafe(no_mangle)]
unsafe extern "C" fn fastmark_document_free(p: *mut Document) {
    drop(unsafe { Box::from_raw(p) });
}
#[unsafe(no_mangle)]
unsafe extern "C" fn fastmark_string_free(p: *mut c_char) {
    drop(unsafe { CString::from_raw(p) });
}
#[unsafe(no_mangle)]
unsafe extern "C" fn fastmark_open(doc: &mut Document, p: *const c_char) -> *mut c_char {
    let json = match Document::open(unsafe { path(p) }) {
        Ok((next, text)) => {
            *doc = next;
            serde_json::json!({"text":text})
        }
        Err(e) => serde_json::json!({"error":file_error(e)}),
    };
    owned(json.to_string())
}
#[unsafe(no_mangle)]
unsafe extern "C" fn fastmark_save(
    doc: &mut Document,
    p: *const c_char,
    text: *const c_char,
    len: usize,
) -> *mut c_char {
    match doc.save(unsafe { path(p) }, unsafe { utf8(text, len) }) {
        Ok(()) => std::ptr::null_mut(),
        Err(e) => owned(file_error(e)),
    }
}
#[unsafe(no_mangle)]
unsafe extern "C" fn fastmark_render(
    p: *const c_char,
    len: usize,
    retain_source: bool,
) -> *mut Rendered {
    Box::into_raw(Box::new(markdown::render(
        unsafe { utf8(p, len) },
        retain_source,
    )))
}
#[unsafe(no_mangle)]
unsafe extern "C" fn fastmark_render_free(p: *mut Rendered) {
    drop(unsafe { Box::from_raw(p) });
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_shared_edges(
    old: &Rendered,
    new: &Rendered,
    prefix: &mut usize,
    suffix: &mut usize,
) {
    (*prefix, *suffix) = markdown::shared_edges(old, new);
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_block_count(doc: &Rendered) -> usize {
    doc.blocks.len()
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_block(doc: &Rendered, i: usize, len: &mut usize) -> *const u8 {
    let block = &doc.blocks[i];
    *len = block.len();
    block.as_ptr()
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_raw_block(doc: &Rendered, i: usize, len: &mut usize) -> *const u8 {
    let Some(raw) = doc.raw_block(i) else {
        *len = 0;
        return std::ptr::null();
    };
    *len = raw.len();
    raw.as_ptr()
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_note(doc: &Rendered, id: usize) -> usize {
    doc.notes.get(&id).copied().unwrap_or(doc.blocks.len())
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_block_at(doc: &Rendered, line: f64, fraction: &mut f64) -> usize {
    if line >= doc.line_count as f64 || doc.lines.is_empty() {
        *fraction = 0.0;
        return doc.lines.len();
    }
    let i = doc
        .lines
        .partition_point(|r| r.start as f64 <= line)
        .saturating_sub(1);
    let range = &doc.lines[i];
    *fraction = ((line - range.start as f64) / range.len().max(1) as f64).clamp(0.0, 1.0);
    i
}
#[unsafe(no_mangle)]
extern "C" fn fastmark_line_at(doc: &Rendered, index: usize, fraction: f64) -> f64 {
    doc.lines.get(index).map_or(doc.line_count as f64, |range| {
        range.start as f64 + fraction * range.len() as f64
    })
}
