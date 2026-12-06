use std::fs::{File, OpenOptions};
use std::io;
use std::os::windows::{
    ffi::OsStrExt,
    fs::OpenOptionsExt,
    io::{AsRawHandle, FromRawHandle, OwnedHandle},
};
use std::path::Path;
use windows_sys::Win32::{
    Foundation::{WAIT_ABANDONED, WAIT_OBJECT_0},
    Storage::FileSystem::{
        BY_HANDLE_FILE_INFORMATION, FILE_FLAG_BACKUP_SEMANTICS, GetFileInformationByHandle,
        ReplaceFileW,
    },
    System::Threading::{CreateMutexW, INFINITE, ReleaseMutex, WaitForSingleObject},
};

fn file_info(file: &File) -> io::Result<BY_HANDLE_FILE_INFORMATION> {
    let mut info = BY_HANDLE_FILE_INFORMATION::default();
    if unsafe { GetFileInformationByHandle(file.as_raw_handle(), &mut info) } == 0 {
        return Err(io::Error::last_os_error());
    }
    Ok(info)
}

fn number(high: u32, low: u32) -> u64 {
    (u64::from(high) << 32) | u64::from(low)
}

pub(super) type FileVersion = (u32, u64, u64, u64);

pub(super) fn version(file: &File) -> io::Result<FileVersion> {
    let info = file_info(file)?;
    Ok((
        info.dwVolumeSerialNumber,
        number(info.nFileIndexHigh, info.nFileIndexLow),
        number(
            info.ftLastWriteTime.dwHighDateTime,
            info.ftLastWriteTime.dwLowDateTime,
        ),
        number(info.nFileSizeHigh, info.nFileSizeLow),
    ))
}

pub(super) struct SaveLock(OwnedHandle);

impl Drop for SaveLock {
    fn drop(&mut self) {
        unsafe { ReleaseMutex(self.0.as_raw_handle()) };
    }
}

pub(super) fn lock_directory(dir: &Path) -> io::Result<SaveLock> {
    // Win32 byte-range locks apply to files. Name the mutex by directory identity
    // so different spellings of the same path serialize the compare and replace.
    let directory = OpenOptions::new()
        .access_mode(0)
        .custom_flags(FILE_FLAG_BACKUP_SEMANTICS)
        .open(dir)?;
    let info = file_info(&directory)?;
    let name = format!(
        "Global\\Fastmark.Save.{:x}.{:x}\0",
        info.dwVolumeSerialNumber,
        number(info.nFileIndexHigh, info.nFileIndexLow)
    );
    let wide: Vec<_> = name.encode_utf16().collect();
    let mutex = unsafe { CreateMutexW(std::ptr::null(), 0, wide.as_ptr()) };
    if mutex.is_null() {
        return Err(io::Error::last_os_error());
    }
    let handle = unsafe { OwnedHandle::from_raw_handle(mutex) };
    match unsafe { WaitForSingleObject(mutex, INFINITE) } {
        WAIT_OBJECT_0 | WAIT_ABANDONED => Ok(SaveLock(handle)),
        _ => Err(io::Error::last_os_error()),
    }
}

pub(super) fn replace(temp: &Path, target: &Path) -> io::Result<()> {
    if !target.try_exists()? {
        return std::fs::rename(temp, target);
    }
    // Keep the existing file's ACL and other NTFS metadata on replacement.
    let wide = |p: &Path| p.as_os_str().encode_wide().chain([0]).collect::<Vec<_>>();
    let target = wide(target);
    let temp = wide(temp);
    if unsafe {
        ReplaceFileW(
            target.as_ptr(),
            temp.as_ptr(),
            std::ptr::null(),
            0,
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        )
    } == 0
    {
        return Err(io::Error::last_os_error());
    }
    Ok(())
}
