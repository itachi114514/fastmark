use crate::language::message;
use std::fs::{self, File, OpenOptions};
use std::io::{self, Read, Write};
#[cfg(unix)]
use std::os::unix::fs::{MetadataExt, OpenOptionsExt};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};

#[cfg(windows)]
mod windows;
#[cfg(windows)]
use windows::{FileVersion, lock_directory, replace, version};

#[cfg(unix)]
use fs::rename as replace;
#[cfg(unix)]
type FileVersion = (u64, u64, i64, i64, u64);

#[cfg(unix)]
fn lock_directory(dir: &Path) -> io::Result<File> {
    let parent = File::open(dir)?;
    parent.lock()?;
    Ok(parent)
}

#[derive(Default)]
pub struct Document {
    path: Option<PathBuf>,
    version: Option<FileVersion>,
    bom: bool,
    crlf: bool,
}

#[cfg(unix)]
fn version(file: &File) -> io::Result<FileVersion> {
    Ok(metadata_version(&file.metadata()?))
}

#[cfg(unix)]
fn metadata_version(meta: &fs::Metadata) -> FileVersion {
    (
        meta.dev(),
        meta.ino(),
        meta.mtime(),
        meta.mtime_nsec(),
        meta.len(),
    )
}
fn path_version(path: &Path) -> io::Result<FileVersion> {
    #[cfg(unix)]
    {
        Ok(metadata_version(&fs::metadata(path)?))
    }
    #[cfg(windows)]
    {
        version(&File::open(path)?)
    }
}

fn conflict() -> io::Error {
    io::Error::other(message(
        "The file has changed on disk. Use Save As to keep your changes.",
        "磁盘文件已改变。可用“另存为”保留当前修改。",
    ))
}

impl Document {
    pub fn open(path: &Path) -> io::Result<(Self, String)> {
        let path = std::path::absolute(path)?;
        let mut file = File::open(&path)?;
        let before = version(&file)?;
        let mut raw = String::new();
        file.read_to_string(&mut raw)?;
        if raw.contains('\0') {
            return Err(io::Error::other(message(
                "The file contains binary data.",
                "文件包含二进制数据",
            )));
        }
        if before != version(&file)? {
            return Err(conflict());
        }
        let bom = raw.starts_with('\u{feff}');
        let text = raw.strip_prefix('\u{feff}').unwrap_or(&raw);
        let crlf = text
            .split_once('\n')
            .is_some_and(|(first, _)| first.ends_with('\r'));
        Ok((
            Self {
                path: Some(path),
                version: Some(before),
                bom,
                crlf,
            },
            text.replace("\r\n", "\n"),
        ))
    }
    pub fn save(&mut self, path: &Path, text: &str) -> io::Result<()> {
        static NEXT: AtomicU64 = AtomicU64::new(0);
        let path = std::path::absolute(path)?;
        let target = match fs::canonicalize(&path) {
            Ok(target) => target,
            Err(e) if e.kind() == io::ErrorKind::NotFound && !path.is_symlink() => path.clone(),
            Err(e) => return Err(e),
        };
        let dir = target
            .parent()
            .ok_or_else(|| io::Error::other(message("Invalid file name.", "无效的文件名")))?;
        let _lock = lock_directory(dir)?;
        let check = || -> io::Result<()> {
            if self.path.as_ref() == Some(&path) && path_version(&path).ok() != self.version {
                return Err(conflict());
            }
            Ok(())
        };
        check()?;
        let mut options = OpenOptions::new();
        options.write(true).create_new(true);
        #[cfg(unix)]
        options.mode(0o600);
        let (temp, mut file) = loop {
            let temp = dir.join(format!(
                ".fastmark-{}-{}",
                std::process::id(),
                NEXT.fetch_add(1, Ordering::Relaxed)
            ));
            match options.open(&temp) {
                Ok(f) => break (temp, f),
                Err(e) if e.kind() == io::ErrorKind::AlreadyExists => continue,
                Err(e) => return Err(e),
            }
        };
        let result: io::Result<_> = (|| {
            if self.bom {
                file.write_all(b"\xef\xbb\xbf")?;
            }
            if self.crlf {
                file.write_all(text.replace('\n', "\r\n").as_bytes())?;
            } else {
                file.write_all(text.as_bytes())?;
            }
            #[cfg(unix)]
            if let Ok(meta) = fs::metadata(&target) {
                file.set_permissions(meta.permissions())?;
            }
            file.sync_all()?;
            #[cfg(unix)]
            let saved = version(&file)?;
            drop(file);
            // Windows finalizes the last-write time when the write handle closes.
            #[cfg(windows)]
            let saved = version(&File::open(&temp)?)?;
            check()?;
            replace(&temp, &target)?;
            Ok(saved)
        })();
        if result.is_err() {
            let _ = fs::remove_file(&temp);
        }
        self.version = Some(result?);
        self.path = Some(path);
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn roundtrip_and_conflict() {
        let path = std::env::temp_dir().join(format!("fastmark 笔记 📝-{}.md", std::process::id()));
        fs::write(&path, b"\xef\xbb\xbfone\r\ntwo").unwrap();
        let (mut doc, text) = Document::open(&path).unwrap();
        assert_eq!(text, "one\ntwo");
        doc.save(&path, "three\nfour").unwrap();
        assert_eq!(fs::read(&path).unwrap(), b"\xef\xbb\xbfthree\r\nfour");
        doc.save(&path, "edited again").unwrap();
        assert_eq!(fs::read(&path).unwrap(), b"\xef\xbb\xbfedited again");
        fs::write(&path, "external").unwrap();
        assert!(doc.save(&path, "changed").is_err());
        assert_eq!(fs::read_to_string(&path).unwrap(), "external");
        let copy = path.with_extension("copy.md");
        doc.save(&copy, "saved elsewhere").unwrap();
        assert_eq!(Document::open(&copy).unwrap().1, "saved elsewhere");
        fs::remove_file(copy).unwrap();
        fs::remove_file(path).unwrap();
    }

    #[test]
    fn concurrent_saves_keep_one_revision() {
        let path =
            std::env::temp_dir().join(format!("fastmark-concurrent-{}.md", std::process::id()));
        Document::default().save(&path, "original").unwrap();
        let barrier = std::sync::Barrier::new(2);
        std::thread::scope(|scope| {
            let save = |text| {
                let (mut doc, _) = Document::open(&path).unwrap();
                barrier.wait();
                doc.save(&path, text).is_ok()
            };
            let first = scope.spawn(move || save("first"));
            let second = save("other");
            assert_ne!(first.join().unwrap(), second);
            assert_eq!(
                fs::read_to_string(&path).unwrap(),
                if second { "other" } else { "first" }
            );
        });
        fs::remove_file(path).unwrap();
    }
}
