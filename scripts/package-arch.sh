#!/usr/bin/env bash
# Build an installable package and a source package without changing the host system.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
project_root=$PWD
version=$(python -c 'import tomllib; print(tomllib.load(open("Cargo.toml", "rb"))["package"]["version"])')
output="$project_root/dist/arch"
mkdir -p "$output"
archive="$output/fastmark-$version.tar.gz"

# Explicit source list excludes caches, local releases, and Git metadata.
tar --sort=name --mtime="@${SOURCE_DATE_EPOCH:-$(git log -1 --format=%ct)}" \
    --owner=0 --group=0 --numeric-owner \
    --transform="s,^,fastmark-$version/," -cf - \
    Cargo.toml Cargo.lock rust-toolchain.toml build.rs Makefile LICENSE README.md \
    src native assets docs examples plugins packaging scripts | gzip -n > "$archive"
checksum=$(sha256sum "$archive")
checksum=${checksum%% *}
sed -e "s/@VERSION@/$version/g" -e "s/@SHA256@/$checksum/g" \
    packaging/arch/PKGBUILD.in > "$output/PKGBUILD"

cd "$output"
# Keep all build and package products under the ignored dist directory.
export BUILDDIR="$output" PKGDEST="$output" SRCDEST="$output" SRCPKGDEST="$output"
export PKGEXT='.pkg.tar.zst' SRCEXT='.src.tar.gz'
makepkg --printsrcinfo > .SRCINFO
makepkg --cleanbuild --force "$@"
makepkg --allsource --force
sha256sum -- "fastmark-$version-1-x86_64.pkg.tar.zst" \
    "fastmark-$version-1.src.tar.gz" > SHA256SUMS
printf '\nPackages and checksums: %s\n' "$output"
