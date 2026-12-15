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
sh "$fixtures/../../../tea/windows/tests/json-smoke.sh" tea
echo 'tea smoke passed'
