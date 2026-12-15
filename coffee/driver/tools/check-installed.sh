#!/usr/bin/env bash
# Linux smoke test for an unpacked SDK. No checkout or compiler overrides.
set -euo pipefail
unset CDPATH
export LC_ALL=C
ulimit -c 0

if [[ $# != 2 || $1 != /* || $2 != /* || $1 == *:* ]]; then
    echo "usage: $0 /absolute/SDK_ROOT /absolute/SCRATCH" >&2
    exit 2
fi
sdk=${1%/}
for tool in coffee2 tea cfjit cfld cflsp cfprof; do
    if [[ ! -f $sdk/bin/$tool || ! -x $sdk/bin/$tool ]]; then
        echo "missing executable: $sdk/bin/$tool" >&2
        exit 2
    fi
done
mkdir -p -- "$2"
work=$(mktemp -d -- "$2/installed.XXXXXXXX")
echo "work=$work"
mkdir "$work/Tea project" "$work/Standalone jobs"
cd -- "$work/Tea project"
out="$work/stdout"

fail() {
    echo "FAIL: $*" >&2
    cat "$out" >&2
    exit 1
}

# Use bare command names, including when Tea starts coffee2. Do not inherit
# a development toolchain, include paths or a previously installed SDK.
run() {
    echo "checking $*"
    env -i PATH="$sdk/bin:/usr/bin:/bin" TMPDIR="$work" TMP="$work" TEMP="$work" \
        "$@" >"$out" || fail "$* exited $?"
}

expect_output() {
    printf '%s\n' "$@" | cmp -s - "$out" || fail "expected output: $*"
}

# Compare the complete versions, including any development suffix.
number='(0|[1-9][0-9]*)'
identifier='[[:alnum:]-]+(\.[[:alnum:]-]+)*'
version_re="(^|[[:space:]])v?($number\.$number\.$number(-$identifier)?(\+$identifier)?)($|[[:space:]])"
version=
for tool in coffee2 tea; do
    run "$tool" --help
    grep -Eiq "usage:[[:space:]]+$tool([[:space:]]|$)" "$out" || fail "$tool help has no usage"
    run "$tool" --version
    [[ $(<"$out") =~ $version_re ]] || fail "$tool has no version number"
    found=${BASH_REMATCH[2]}
    [[ -z $version || $found == "$version" ]] || fail "coffee2 $version differs from tea $found"
    version=$found
done
for tool in cfjit cfld cflsp cfprof; do
    run "$tool" --version
    expect_output "$tool $version"
done

run tea doctor
grep -Fxq "std: $sdk/library/std/src/std.cf" "$out" || fail "wrong installed library"
run tea init hello
[[ -s coffee.toml && -s src/main.cf && -s tests/test_main.cf ]] || fail "incomplete tea init"
run tea fmt --check
printf 'def value()->int:\n    return 1\n' > src/示例.cf
run tea fmt src/示例.cf
grep -Fxq 'def value() -> int:' src/示例.cf || fail 'UTF-8 source was not formatted'
run tea fmt --check src tests
run tea check -j 1
run tea lock
[[ -s coffee.lock ]] || fail "missing or empty coffee.lock"
run tea lock --check
run tea test --json -j 1
expect_output '{"file":"tests/test_main.cf","status":"success","exit_code":0,"cached":false,"output":""}'
run tea run -j 1
# The incremental build may print a summary before the program starts.
grep -Fxq 'Hello, Coffee!' "$out" || fail "missing greeting"

reject_check() {
    local rc=0
    env -i PATH="$sdk/bin:/usr/bin:/bin" TMPDIR="$work" TMP="$work" TEMP="$work" \
        tea check --json -j 1 > "$out" || rc=$?
    [[ $rc == 1 && $(wc -l < "$out") == 1 ]] || fail 'expected one failing diagnostic'
    grep -Fq "$1" "$out" || fail "missing diagnostic $1"
}
printf 'def main() -> int:\n    return True\n' > src/main.cf
reject_check '"expected":"int","actual":"bool"'
printf 'from absent import value\ndef main() -> int:\n    return value()\n' > src/main.cf
reject_check '"category":"import","code":600'

cd -- "$work/Standalone jobs"
cat > job.cf <<'CF'
from std import println

class Job:
    name: str

    def rename(mut self, name: str):
        self.name = clone name

def show(job: Job):
    print(f"queued {job.name}\n")

def run(take job: Job):
    println(f"running {job.name}")

def main() -> int:
    job = Job(name="draft")
    show(job)
    job.rename("index")
    run(job)
    return 0
CF
run coffee2 job.cf -j 1 -o job
run ./job
expect_output 'queued draft' 'running index'

# An explicit import must not be needed to locate the print prelude.
cat > plain.cf <<'CF'
def main() -> int:
    print("installed std\n")
    return 0
CF
run coffee2 plain.cf -j 1 -o plain
run ./plain
expect_output 'installed std'

# Copy only the shipped example. Its original location must not help resolve imports.
cp -- "$sdk/library/std/examples/config.cf" config.cf
run coffee2 config.cf -j 1 -o config
printf '%s\n' '{"host":"sdk-test","port":4321}' > config.json
run ./config
expect_output 'sdk-test:4321'

# The server must resolve imports without Tea injecting an include path.
frame() { printf 'Content-Length: %s\r\n\r\n%s' "${#1}" "$1"; }
{
    frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}'
    frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
    frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///sdkcheck.cf","version":1,"text":"from std import println\ndef main():\n    println(\"installed\")\n"}}}'
    frame '{"jsonrpc":"2.0","id":2,"method":"shutdown","params":{}}'
    frame '{"jsonrpc":"2.0","method":"exit"}'
} > requests
run cflsp < requests
grep -Fq '"diagnostics":[]' "$out" || fail 'cflsp cannot load the installed std'

# Leave both kits in place. The compiler bytes, arguments, caller and
# previous winning file remain unchanged when the selected SDK changes.
mkdir "$work/Resolution"
cd "$work/Resolution"
mkdir -p src tests objects links override/std/src
probe() { printf 'def value() -> int:\n    return %s\n' "$2" > "$1/std/src/sdkprobe.cf"; }
for kit in A B; do
    mkdir -p "$kit/bin" "$kit/library/std/src"
    cp "$sdk/bin/coffee2" "$kit/bin/"
done
probe A/library 21
probe B/library 37
probe override 48
printf 'from std.sdkprobe import value\ndef main() -> int:\n    return value()\n' > src/main.cf
compile() {
    local kit=$1 expected=$2 rc=0
    shift 2
    PATH="$PWD/$kit:$sdk/bin:/usr/bin:/bin" coffee2 src/main.cf --incremental objects --verify -j 1 "$@" -o app > "$out"
    ./app || rc=$?
    [[ $rc == "$expected" ]] || fail "got $rc with $kit, expected $expected"
}
ln -s ../A/bin/coffee2 links/coffee2
compile links 21
compile B/bin 37
compile B/bin 48 -I override
mkdir -p library/std/src
probe library 59
compile B/bin 59
mv library local-only
compile B/bin 37

# Test and JIT caches share the input scanner. A same-length edit to
# the installed library must force a real test run.
export PATH="$PWD/links:$sdk/bin:/usr/bin:/bin" TMPDIR="$work" TMP="$work" TEMP="$work"
rc=0
tea doctor > "$out" || rc=$?
[[ $rc == 1 ]] || fail 'doctor accepted a missing std entry point'
grep -Fxq "std: missing (required) $PWD/A/library/std/src/std.cf" "$out" || fail 'doctor chose the wrong SDK'
printf 'from sdkprobe import value\ndef main() -> int:\n    return value()\n' > plain.cf
if coffee2 plain.cf -j 1 -o unintended > "$out"; then fail 'SDK leaked into plain imports'; fi
grep -Fq "module 'sdkprobe' not found" "$out" || fail 'unexpected plain import failure'
printf '[package]\nname = "demo"\nversion = "0.1.0"\n[build]\nmain = "src/main.cf"\ninclude = ["src"]\n' > coffee.toml
printf 'from std.sdkprobe import value\ndef main() -> int:\n    return value() - 21\n' > tests/test_probe.cf
tea test --cache --json -j 1 > "$out"
grep -Fq '"cached":false' "$out" || fail 'expected a cold test'
tea test --cache --json -j 1 > "$out"
grep -Fq '"cached":true' "$out" || fail 'expected a cache hit'
tea jit --no-run
cp target/jit/main.cflib first.cflib
probe A/library 28
if tea test --cache --json -j 1 > "$out"; then fail 'cached test survived an SDK edit'; fi
grep -Fq '"exit_code":7,"cached":false' "$out" || fail 'expected a new test result'
tea jit --no-run
if cmp -s first.cflib target/jit/main.cflib; then fail 'JIT module survived an SDK edit'; fi
echo "PASS installed Coffee $version"
