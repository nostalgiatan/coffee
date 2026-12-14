#!/usr/bin/env bash
# Run on Linux with a rebuilt host Tea on PATH. The SDK is read-only.
set -euo pipefail
kit=$(cd -- "${1:?usage: check-pack.sh SDK WORK [tea.exe]}" && pwd)
mkdir -p -- "${2:?usage: check-pack.sh SDK WORK [tea.exe]}"
work=$(mktemp -d "$2/tea-pack.XXXXXXXX")
exe=$(realpath -- "${3:-$kit/tea.exe}")
host=$(realpath -- "$(command -v tea)")
cd "$work"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
export WINEPREFIX=${WINEPREFIX:-"$PWD/wine"} WINEDEBUG=-all
echo "Tea pack smoke in $PWD"
cp -- "$exe" tea.exe
exe="$PWD/tea.exe"
mkdir '打包 项目'
cd '打包 项目'

expect() {
    local expected=$1 status=0
    shift
    wine "$exe" "$@" >out 2>err || status=$?
    if [[ $status != "$expected" ]]; then
        cat out err >&2
        echo "tea $* returned $status, expected $expected" >&2
        exit 1
    fi
    if compgen -G '.tea-pack-*' >/dev/null || compgen -G '.tea-unpack-*' >/dev/null; then
        echo 'Unexpected staging residue' >&2
        exit 1
    fi
}

reject() {
    expect 1 unpack "$1" --to rejected
    test ! -e rejected
    test ! -e escape.cf
}

# Use a known-good digest over deliberately malformed records. This tests
# format, ordering, graph and Windows checks independently of hash rejection.
sign_body() {
    cp body forged.pack
    sha256sum body | cut -c1-64 | tr -d '\n' >>forged.pack
}

forge_tree() {
    printf 'coffee-pack 1 sha256\nF coffee.toml\n%s\n' "$(wc -c <coffee.toml)" >body
    cat coffee.toml >>body
    printf 'D src\n%bE\n' "$1" >>body
    sign_body
    reject forged.pack
}

# Two paths to a shared, versioned leaf. Spaces, hidden names, empty
# directories and arbitrary binary source bytes must survive relocation.
mkdir -p src/{a,empty,target} left/src right/src 'base dir/src' 'out dir'
printf '[package]\nname = "demo"\n[build]\nmain = "src/main.cf"\ninclude = ["src"]\n[dependencies]\nleft = "left"\nright = "right"\n[test-dependencies]\nmissing = "unused"\n' >coffee.toml
printf '[package]\nname = "left"\n[dependencies]\nshared = { path = "../base dir", version = "^1.0.0" }\n' >left/coffee.toml
printf '[package]\nname = "right"\n[dependencies]\nshared = ".././base dir"\n' >right/coffee.toml
printf '[package]\r\nname = "shared"\r\nversion = "1.2.3"\r\n' >'base dir/coffee.toml'
printf 'def main() -> int:\n    return 42\n' >src/main.cf
printf '\000\032\377\r\n' >'src/a/binary #1.cfc'
touch src/.hidden.cf src/a.cf src/ignored.o src/target/ignored.cf left/src/left.cf right/src/right.cf
printf 'def value() -> int:\n    return 21\n' >'base dir/src/shared.cf'

"$host" pack --to linux1.pack
"$host" pack --deps --to linux2.pack
for v in 1 2; do
    opts=()
    if [[ $v == 2 ]]; then opts=(--deps); fi
    expect 0 pack "${opts[@]}" --to "win$v.pack"
    cmp "linux$v.pack" "win$v.pack"
    expect 0 unpack "linux$v.pack" --to "out dir/from-linux$v"
    "$host" unpack "win$v.pack" --to "out dir/from-win$v"
    diff -r "out dir/from-linux$v" "out dir/from-win$v"
    cmp 'src/a/binary #1.cfc' "out dir/from-linux$v/src/a/binary #1.cfc"
    test -d "out dir/from-linux$v/src/empty"
    test ! -e "out dir/from-linux$v/src/target"
    test ! -e "out dir/from-linux$v/src/ignored.o"
    (cd "out dir/from-linux$v" && expect 0 pack "${opts[@]}" --to "../again$v.pack")
    cmp "linux$v.pack" "out dir/again$v.pack"

    # Exercise both directions with pre-existing destinations.
    expect 1 pack "${opts[@]}" --to "win$v.pack"
    cmp "linux$v.pack" "win$v.pack"
    printf 'keep' >"out dir/from-linux$v/sentinel"
    expect 1 unpack "linux$v.pack" --to "out dir/from-linux$v"
    printf 'keep' | cmp - "out dir/from-linux$v/sentinel"
    cp "linux$v.pack" damaged.pack
    printf 'X' | dd of=damaged.pack bs=1 seek=42 conv=notrunc status=none
    reject damaged.pack
    grep -Fq 'SHA-256 mismatch' out
    head -c -1 "linux$v.pack" >truncated.pack
    reject truncated.pack
done
cmp coffee.toml 'out dir/from-linux1/coffee.toml'
test ! -e 'out dir/from-linux1/vendor'
cmp 'base dir/src/shared.cf' 'out dir/from-linux2/vendor/shared/src/shared.cf'
grep -Fq '../shared' 'out dir/from-linux2/vendor/left/coffee.toml'
echo 'Both coffee-pack formats passed bidirectional and corruption checks'

for tail in 'F ../../escape.cf\n1\nx' 'F a.cf\n01\nx' 'F b.cf\n0\nF a.cf\n0\n' \
            'F a.cf\n0\nF a.cf\n0\n' 'F A.cf\n0\nF B.cf\n0\nF a.cf\n0\n' \
            'D Dir\nE\nD dir\nE\nF x.cf\n0\n' 'D child.\nE\nF x.cf\n0\n' \
            'D ..\nE\nF x.cf\n0\n' 'F x\\\\y.cf\n0\n' 'F x:stream.cf\n0\n' \
            'F NUL.cf\n0\n' 'F cOm1 .cf\n0\n' 'F CONOUT$.cf\n0\n' 'F x\0.cf\n0\n'; do
    forge_tree "$tail"
done
for pair in 'vendor/left|../../other' '^1.0.0|^9.0.0' 'src/main.cf|src/COM1.cf'; do
    old=${pair%|*}
    new=${pair#*|}
    head -c -64 linux2.pack | LC_ALL=C sed "s@${old//^/\\^}@$new@" >body
    sign_body
    if cmp -s linux2.pack forged.pack; then exit 1; fi
    reject forged.pack
done

expect 2 pack --deps
expect 2 unpack linux1.pack --to
expect 1 pack --deps --to left/src/inside.cf
test ! -e left/src/inside.cf
mkdir existing
expect 1 unpack linux1.pack --to existing
test -z "$(ls -A existing)"
printf 'preserve' >saved.pack
expect 1 pack --to SAVED.pack
printf 'preserve' | cmp - saved.pack
expect 1 unpack linux1.pack --to 'out dir/NUL.txt'
expect 1 pack --to 'out dir/COM1.data'
expect 1 pack --to 'out dir./bad.pack'
expect 1 unpack linux1.pack --to 'out dir/file:stream'
expect 1 unpack linux1.pack --to 'out dir/../out dir/PRN'
test ! -e 'out dir/bad.pack'
test ! -e 'out dir/COM1.data'

# Both graphs are valid Linux bundles. Their vendor layouts cannot be
# represented safely on Windows. Exercise both the writer and the reader.
mkdir -p case-a/src case-b/src
touch case-a/src/a.cf case-b/src/b.cf
cp coffee.toml good.toml
printf '[package]\nname = "demo"\n[dependencies]\nLeaf = "case-a"\nleaf = "case-b"\n' >coffee.toml
printf '[package]\nname = "Leaf"\n' >case-a/coffee.toml
printf '[package]\nname = "leaf"\n' >case-b/coffee.toml
"$host" pack --deps --to aliases.pack
expect 1 pack --deps --to failed.pack
test ! -e failed.pack
reject aliases.pack
printf '[package]\nname = "demo"\n[dependencies]\nAUX = "case-a"\n' >coffee.toml
printf '[package]\nname = "AUX"\n' >case-a/coffee.toml
"$host" pack --deps --to device.pack
expect 1 pack --deps --to failed.pack
test ! -e failed.pack
reject device.pack
mv good.toml coffee.toml

# Wine only exposes some host links as Win32 reparse points.
if wine cmd /c 'mklink /J junction left' >junction.log 2>&1 &&
   wine cmd /c 'dir /al /b' 2>>junction.log | tr -d '\r' | grep -ix 'junction' >/dev/null; then
    expect 1 pack --to junction/bad.pack
    expect 1 unpack linux1.pack --to junction/bad
    test ! -e left/bad.pack
    test ! -e left/bad
    mv coffee.toml original.toml
    sed 's/= "left"/= "junction"/' original.toml >coffee.toml
    expect 1 pack --deps --to bad.pack
    test ! -e bad.pack
else
    echo 'SKIP junction check (Wine did not expose a reparse point)'
fi
echo 'Windows tea pack and unpack smoke passed'
