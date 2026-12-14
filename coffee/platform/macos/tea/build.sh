#!/usr/bin/env bash
# Linux cross build. COFFEE2 must support writable Mach-O data.
set -euo pipefail
if (( $# != 1 )); then echo "usage: $0 OUT" >&2; exit 2; fi
p=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$p/../../.." && pwd)
src=$root/tea/src
shared=$root/tea/windows
mkdir -p -- "$1"
out=$(cd -- "$1" && pwd)
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"

# Sibling imports precede -I. Select whole modules, including the host
# adapters used by the shared dependency, formatter, lock and test code.
cp "$p/"{main,cli,files,init,std_files,names,tea_platform,host_io}.cf "$p/tea_host.cfc" "$stage/"
cp "$shared/"{say,dispatch,dep_host,fmt_host,win_lock,win_test}.cf "$stage/"
cp "$src/"{deps,cmd_fmt}.cf "$root/ir/src/"{txt,build_config}.cf "$stage/"
mkdir -p "$stage/std/src/platform/macos"
cp "$p/platform_files.cf" "$stage/std/src/platform/macos/files.cf"

if grep -En 'syscall\(|/proc/self/|\bopen\(|--no-cc|\.exe"' "$stage/"*.cf; then exit 1; fi
inc=(-I "$stage" -I "$src" -I "$root/driver/src" -I "$root/ir/src" -I "$root/lexer/src" -I "$root/../library")
for cpu in x86_64 aarch64; do
    "${COFFEE2:-coffee2}" "$stage/main.cf" "${inc[@]}" --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/tea-$cpu.o"
done
cp "$stage"/tea-*.o "$p"/{tea_host.c,link.sh,smoke.sh,test_workdir.cf} "$out/"
