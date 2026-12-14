#!/usr/bin/env bash
# Linux cross build. COFFEE2 must support writable Mach-O data.
set -euo pipefail
if (( $# != 1 )); then echo "usage: $0 OUT" >&2; exit 2; fi
p=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$p/../../.." && pwd)
src=$root/tea/src
win=$root/tea/windows
mkdir -p -- "$1"
out=$(cd -- "$1" && pwd)
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"
cp "$p/"{main.cf,std_files.cf,names.cf,tea_host.cfc} "$win/say.cf" "$stage/"
cp "$src/"{deps,cmd_fmt}.cf "$stage/"
sed '/^def read_args()/,/^$/d' "$src/args.cf" > "$stage/args.cf"
cp -R "$root/ir/src" "$stage/ir"
cp "$p/host_io.cf" "$stage/ir/"
sed '/^def host_machine()/,/^$/d' "$root/driver/src/files.cf" > "$stage/files.cf"
mkdir -p "$stage/std/src/platform/macos"
cp "$p/platform_files.cf" "$stage/std/src/platform/macos/files.cf"
# Preserve init's staged writes, identity checks, no-replace publication and rollback.
sed '
    s/syscall(fs.mkdir_at, root, int(self.parent as object), 493)/tea_mkdir(root, self.parent)/
    s/syscall(fs.open_at, self.dir.fd, int(tmp as object), fs.nofollow | 193, 420)/tea_stage(self.dir.fd, tmp)/
    s/syscall(fs.rename_at2, .* 1)/tea_publish(self.dir.fd, self.owned, self.leaf)/
    s/syscall(fs.unlink_at, self.dir.fd, .* 0)/tea_remove(self.dir.fd, self.owned, 0)/
    s/syscall(fs.unlink_at, root, .* 512)/tea_remove(root, self.parent, 1)/
    /let old = StdFd/c\        let old = tea_info(dir.fd, *leaf, 0 as object)
    s/old.fd/old/g
' "$src/cmd_init.cf" > "$stage/cmd_init.cf"
# Reuse Tea's portable serial runner, sorted lock traversal and argv builder.
sed -n '/^from std.mem import/p; /^from tea_win import/p; /^def includes(/,/^# The manifest/{ /^# The manifest/!p; }' "$win/main.cf" |
    sed 's/tea_win/tea_host/g;s/cflsp.exe/cflsp/g;s/let sibling = True/let sibling = False/' > "$stage/dispatch.cf"
sed 's/tea_win/tea_host/g;s/Windows/macOS/g;s/return (path.n.*/return path.n > 0 and path.b[0] == 47/' "$win/dep_host.cf" > "$stage/dep_host.cf"
sed '
    1i from names import read_names
    s/tea_win/tea_host/g;s/tea_names, //;s/free, strcmp/strcmp/
    /    let raw = tea_names/,/        start = i + 1/c\    let leaves = StrBuf.new()\n    if not read_names(\&mut leaves, dir, tests):\n        return False
' "$win/win_lock.cf" > "$stage/lock_host.cf"
sed 's/tea_win/tea_host/g; /    for i in 0..path.n:/,/    return True/c\    return printable(path)' "$win/fmt_host.cf" > "$stage/fmt_host.cf"
sed '
    1i from tea_host import tea_input of c
    s/tea_win/tea_host/g
    s/coffee2.exe/coffee2/g;s/bin.exe/bin/g;s/let sibling = True/let sibling = False/
    /words.push("--no-cc")/d
    /        let w = a.get(i)/a\        if w.is("--cache"):\n            say("tea: test --cache is unsupported on macOS\\n")\n            return 2
    s/tea_test_path(file) == 0/tea_input(file) != 1/
    s/tea_test_path(\*file) == 0/tea_input(*file) != 1/
    /        let cwd = pwd_of()/,/        let full = /c\        let full = clone *dir
    s@program.push(f"{full}/bin")@program.push("./bin")@
    s/not win_name(\&stem).* or tea_same_name/not output_name(\&stem) or tea_same_name/
' "$win/win_test.cf" > "$stage/cmd_test.cf"
if grep -En 'syscall\(|/proc/self/exe|\bopen\(|--no-cc|\.exe"' "$stage/"*.cf; then exit 1; fi
inc=(-I "$stage" -I "$src" -I "$root/driver/src" -I "$stage/ir" -I "$root/lexer/src" -I "$root/../library")
for cpu in x86_64 aarch64; do
    "${COFFEE2:-coffee2}" "$stage/main.cf" "${inc[@]}" --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/tea-$cpu.o"
done
cp "$stage"/tea-*.o "$p"/{tea_host.c,link.sh,smoke.sh,test_workdir.cf} "$out/"
