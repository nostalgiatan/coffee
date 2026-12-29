#!/bin/sh
# Run inside an initialized scratch project, with tea or wine tea.exe as argv.
set -eu
printf 'def main() -> int:\n    return 0\n' > tests/json_pass.cf
cat > 'tests/json_exit.cf' <<'CF'
from libc import puts of c

def main() -> int:
    puts("中\"\\\t\x01")
    return 7
CF
printf 'def main() -> int:\n    return no_such_value\n' > tests/json_bad.cf

# These short diagnostics fit entirely in the Linux log tail. Preserve CR
# from Windows CRT output, but require LF framing for the JSON records.
quote_log() {
    LC_ALL=C awk '
    BEGIN { for (i = 1; i < 32; i++) escape[sprintf("%c", i)] = sprintf("\\u%04x", i)
            escape["\r"] = "\\r"; escape["\t"] = "\\t" }
    {
        for (i = 1; i <= length; i++) {
            c = substr($0, i, 1)
            if (c == "\"" || c == "\\") printf "\\%s", c
            else printf "%s", (c in escape ? escape[c] : c)
        }
        printf "\\n"
    }' "$1"
}
pass='{"file":"tests/json_pass.cf","status":"success","exit_code":0,"cached":false,"output":""}'
"$@" test --json -j 1 tests/json_pass.cf > single.jsonl
printf '%s\n' "$pass" | cmp - single.jsonl

# Reuse only complete successes. Changes in another search input, logs,
# status or a damaged record must all force a fresh compile and run.
cache_check() {
    expected=$1
    shift
    "$@" test --json --cache -j 1 tests/json_pass.cf > single.jsonl
    printf '%s\n' "$pass" | sed "s/\"cached\":false/\"cached\":$expected/" | cmp - single.jsonl
}
if [ "${TEA_SERIAL_CACHE:-0}" = 1 ]; then
    cache_check false "$@"
    cache_check true "$@"
    printf '# changed\n' >> tests/json_exit.cf
    cache_check false "$@"
    cache_check true "$@"
    record=target/test/json_pass
    printf 'stale' > "$record/run.log"
    cache_check false "$@"
    printf '0x' > "$record/status"
    cache_check false "$@"
    printf 'truncated' > "$record/result.cache"
    cache_check false "$@"
    cache_check true "$@"
    "$@" test --json -j 1 tests/json_pass.cf > single.jsonl
    printf '%s\n' "$pass" | cmp - single.jsonl
    test ! -e "$record/result.cache"
fi

rc=0
"$@" test -j 1 --json tests/json_pass.cf 'tests/json_exit.cf' tests/json_bad.cf > mixed.jsonl || rc=$?
test "$rc" = 1
run='target/test/json_exit/run.log'
compile=target/test/json_bad/compile.log
grep -F 'json_bad.cf' "$compile" >/dev/null
case "$(quote_log "$run")" in
    '中\"\\\t\u0001\n'|'中\"\\\t\u0001\r\n') ;;
    *) exit 1 ;;
esac
{
    printf '%s\n' "$pass"
    printf '{"file":"tests/json_exit.cf","status":"exit","exit_code":7,"cached":false,"output":"%s"}\n' "$(quote_log "$run")"
    printf '{"file":"tests/json_bad.cf","status":"compile","exit_code":null,"cached":false,"output":"%s"}\n' "$(quote_log "$compile")"
} > expected.jsonl
cmp expected.jsonl mixed.jsonl

rc=0
"$@" test --json -j 1 tests/json_pass.cf tests/json_pass.cf > empty.jsonl 2> duplicate.err || rc=$?
test "$rc" = 1
test ! -s empty.jsonl
test -s duplicate.err
