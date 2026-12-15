#!/bin/sh
# After link.sh, put the native coffee2 on PATH or next to tea.
set -eux
cd "$(dirname "$0")"
export PATH="$PWD:$PATH"
fixtures=$PWD
test -x ./tea
command -v coffee2 >/dev/null
scratch=$(mktemp -d "$PWD/tea-smoke.XXXXXXXX")
cleanup() {
    rc=$?
    if [ "$rc" != 0 ]; then
        for log in "$scratch"/target/test/*/*.log; do
            if [ -s "$log" ]; then
                echo "$log" >&2
                tail -n 30 "$log" >&2
            fi
        done
    fi
    rm -rf -- "$scratch"
}
trap cleanup EXIT
export TMPDIR="$scratch" TMP="$scratch" TEMP="$scratch"
cd "$scratch"
tea init demo
expect_code() {
    want=$1
    shift
    code=0
    "$@" > "$scratch/expected.log" 2>&1 || code=$?
    if [ "$code" != "$want" ]; then
        cat "$scratch/expected.log" >&2
        echo "expected status $want, got $code for $*" >&2
        exit 1
    fi
}
expect_code 1 tea init again
# The preview compiler and Tea may be in separate output directories.
# Use a private SDK fixture so the preview needs no installed std.
(
    mkdir fmt-doctor
    cd fmt-doctor
    here=$(pwd -P)
    mkdir -p "Mac kit/bin" "Mac kit/library/std/src" links skip/coffee2 flat
    printf '#!/bin/sh\nexit 99\n' > "Mac kit/bin/coffee2"
    chmod +x "Mac kit/bin/coffee2"
    ln -s "../Mac kit/bin/coffee2" links/coffee2
    expect_code 2 tea doctor extra
    expect_code 1 env PATH=skip:links "$fixtures/tea" doctor
    grep -Fx "std: missing (required) $here/Mac kit/library/std/src/std.cf" "$scratch/expected.log"
    touch "Mac kit/library/std/src/std.cf"
    expect_code 0 env PATH=skip:links "$fixtures/tea" doctor
    grep -Fx 'coffee2: links/coffee2' "$scratch/expected.log"
    grep -Fx "std: $here/Mac kit/library/std/src/std.cf" "$scratch/expected.log"
    cp "Mac kit/bin/coffee2" flat/
    mkdir -p flat/library/std/src
    touch flat/library/std/src/std.cf
    expect_code 0 env PATH=flat "$fixtures/tea" doctor
    grep -Fx "std: $here/flat/library/std/src/std.cf" "$scratch/expected.log"
    mkdir -p library/std/src
    touch library/std/src/std.cf
    expect_code 0 tea doctor
    grep -Fx 'std: library/std/src/std.cf' "$scratch/expected.log"
    expect_code 1 env PATH=skip "$fixtures/tea" doctor
    grep -Fx 'coffee2: missing (required)' "$scratch/expected.log"

    expect_code 1 tea fmt
    mkdir -p src/子 tests/pkg empty
    expect_code 1 tea fmt --check
    grep -Fx 'tea fmt: no .cf files found in src/ or tests/' "$scratch/expected.log"
    for dir in .hidden target build dist node_modules; do
        mkdir "src/$dir"
        printf 'x=1' > "src/$dir/a.cf"
    done
    touch tests/pkg/coffee.toml
    for file in other.cf src/.skip.cf src/api.cfc tests/pkg/a.cf src/z.cf 'src/子/咖啡 ☕.cf' tests/a.cf; do
        printf 'x=1' > "$file"
    done
    ln -s ../other.cf tests/link.cf
    ln -s .. tests/up
    expect_code 1 tea fmt --check
    test "$(cat "$scratch/expected.log")" = "$(printf 'src/z.cf\nsrc/子/咖啡 ☕.cf\ntests/a.cf')"
    expect_code 1 tea fmt src/ empty
    grep -Fx 'tea fmt: no .cf files found in empty' "$scratch/expected.log"
    expect_code 2 tea fmt src later.txt
    test "$(cat src/z.cf)" = 'x=1'
    tea fmt
    tea fmt --check src/ tests
    test "$(cat 'src/子/咖啡 ☕.cf')" = 'x = 1'
    test "$(cat tests/a.cf)" = 'x = 1'
    test "$(cat tests/pkg/a.cf)" = 'x=1'
    expect_code 1 tea fmt tests/up
    expect_code 1 tea fmt tests/up/other.cf
    expect_code 1 tea fmt tests/link.cf
    test "$(cat other.cf)" = 'x=1'
    tea fmt tests/pkg 'src/子/咖啡 ☕.cf'
    test "$(cat tests/pkg/a.cf)" = 'x = 1'
)
mkdir -p local/src
printf '[package]\nname = "helper"\n' > local/coffee.toml
printf 'def code() -> int:\n    return 7\n' > local/src/helper.cf
printf '\n[test-dependencies]\nhelper = "local"\n' >> coffee.toml
test "$(tea deps --test)" = 'helper -> local/src'
tea lock
tea lock --check
test "$(tea lsp --test --locked --server /bin/echo)" = '-I src -I local/src --test'
tea check -j 1 --locked
test ! -e target
tea build -j 1
test -x target/build/demo
greeting=$(tea run --locked -j 1 -- 'two words')
test "$greeting" = 'Hello, Coffee!'
expect_code 1 tea run --compiler /usr/bin/true
test "$(target/build/demo)" = 'Hello, Coffee!'
cp "$fixtures/test_workdir.cf" tests/
tea test -j 1 --locked
test "$(cat target/test/test_main/status)" = 0
test "$(cat target/test/test_workdir/run.log)" = 'isolated test'
test "$(cat target/test/list)" = "$(printf 'tests/test_main.cf\ntests/test_workdir.cf')"
printf 'from helper import code\n\ndef main()->int:\n    return code()\n' > tests/exit.cf
tea fmt tests/exit.cf
tea fmt --check tests/exit.cf
expect_code 1 tea test -j 1 tests/exit.cf
test "$(cat target/test/exit/status)" = 7
cp local/src/helper.cf src/main.cf
printf '\ndef main() -> int:\n    return code()\n' >> src/main.cf
expect_code 7 tea run --locked -j 1

# Tea expands defaults once and forwards test mode to the language server.
cat >>coffee.toml <<'EOF'

[features]
default = ["fast"]
fast = ["math"]
math = []
extra = []
EOF
tea lock
test "$(tea lsp --test --locked --server /bin/echo)" = '-I src -I local/src --test --features=fast,math'
test "$(tea lsp --no-default-features --features extra --server /bin/echo)" = '-I src --features=extra'
test "$(tea lsp --features=extra,fast --target=x86_64-windows --server /bin/echo)" = '-I src --features=fast,math,extra --target=x86_64-windows'
expect_code 1 tea lsp --features missing --server /bin/echo
expect_code 2 tea test --features=fast,
cat >src/main.cf <<'EOF'
when build.feature("math"):
    def main() -> int:
        return 42
elif build.feature("extra"):
    def main() -> int:
        return 13
else:
    def main() -> int:
        return 7
EOF
tea check -j 1 --locked --features extra
check_args=$(tea check -j 1 --no-default-features --features extra --target=x86_64-windows --compiler /bin/echo)
case " $check_args " in
    *" --features=extra --target=x86_64-windows "*) ;;
    *) exit 1 ;;
esac
tea build -j 1 --locked
expect_code 42 target/build/demo
expect_code 7 tea run -j 1 --no-default-features
expect_code 13 tea run -j 1 --no-default-features --features=extra -- --features missing
expect_code 1 tea run -j 1 --features fast --compiler /usr/bin/true
expect_code 2 tea run -j 1 --target=x86_64-windows
expect_code 13 target/build/demo
cat >tests/features.cf <<'EOF'
when build.test and build.feature("math"):
    def main() -> int:
        return 0
else:
    def main() -> int:
        return 3
EOF
tea test -j 1 --locked tests/features.cf
expect_code 1 tea test -j 1 --no-default-features tests/features.cf
test "$(cat target/test/features/status)" = 3
tea test -j 1 --no-default-features --features fast tests/features.cf
expect_code 2 tea test -j 1 --target=x86_64-windows tests/features.cf
printf '# changed\n' >> local/src/helper.cf
expect_code 1 tea lock --check
expect_code 1 tea build --locked
expect_code 2 tea build --incremental
expect_code 2 tea test --cache
expect_code 2 tea build --debug
expect_code 2 tea jit
sh "$fixtures/check-json.sh" tea
echo 'tea smoke passed'
