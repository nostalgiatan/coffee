#!/usr/bin/env bash
# Usage on Debian or Ubuntu with MinGW-w64 and coffee2 on PATH.
set -euo pipefail
version=${1:?usage: package.sh VERSION OUT}
[[ $version =~ ^[a-zA-Z0-9][a-zA-Z0-9._-]*$ ]] || exit 2
mkdir -p -- "${2:?output directory required}"
out=$(cd -- "$2" && pwd)
stage=$(mktemp -d "$out/pkg.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
name="coffee-$version-windows-x86_64"
"$(dirname "$0")/build.sh" "$stage/$name"
# Keep the runtime notices from the toolchain that built this SDK.
mkdir "$stage/$name/third-party"
for pkg in mingw-w64-common gcc-mingw-w64-base; do
    cp "/usr/share/doc/$pkg/copyright" "$stage/$name/third-party/$pkg.txt"
done
(
    cd "$stage"
    zip -qr "$name.zip" "$name"
    unzip -tq "$name.zip"
    sha256sum "$name.zip" > "$name.zip.sha256"
    mv "$name.zip" "$name.zip.sha256" "$out/"
)
echo "$out/$name.zip"
