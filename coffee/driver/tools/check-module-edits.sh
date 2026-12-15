#!/usr/bin/env bash
# Linux, Bash coproc and coreutils. Usage: check-module-edits.sh COMPILER SCRATCH-DIR
set -euo pipefail
export LC_ALL=C
unset CDPATH
ulimit -c 0
if [[ $# != 2 || -z ${1:-} || -z ${2:-} ]]; then
    echo "usage: check-module-edits.sh COMPILER SCRATCH-DIR" >&2
    exit 2
fi
cc=$1
if [[ $cc != */* && ! -f $cc ]]; then cc=$(command -v "$cc" || :); fi
[[ -f $cc && -x $cc ]] || { echo "not executable: $1" >&2; exit 2; }
[[ $cc == /* ]] || cc=$PWD/$cc
mkdir -p -- "$2"
cd -P -- "$2"
run=$(mktemp -d "$PWD/module-edits.XXXXXXXX")
cd "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"
args=(entry.cf -I first -I other --static --function-units -j 1 --verify --time)
step=startup
worker=
last=

fail() {
    echo "FAIL $step: $* (see $run)" >&2
    exit 1
}

cleanup() {
    if [[ -n $worker ]]; then
        kill -TERM "$worker" 2>/dev/null || :
        wait "$worker" 2>/dev/null || :
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM PIPE

expect() {
    local byte rc=0
    IFS= read -r -d '' -n 1 -t 10 -u "$reader" byte || rc=$?
    if [[ $1 == EOF && $rc == 1 ]]; then return; fi
    [[ $rc == 0 && $byte == "$1" ]] ||
        fail "expected $1, got $(printf '%q' "$byte") (read status $rc, see session.err)"
}

# Select diagnostics, including totals, excerpts, columns and help. Phase
# times and reuse counters vary independently of the source diagnostics.
diagnostics() {
    awk '/^front end: .*errors|^.*\.cf:[0-9]+:|^(error|warning):|^  (\||help:|note:)/' "$1"
}

run_app() {
    local rc=0
    [[ -s $1 && -x $1 ]] || fail "missing executable $1"
    timeout -k 1s 3s "$1" </dev/null >"$2" 2>&1 || rc=$?
    [[ $rc == "$3" ]] || fail "$1 exited $rc, expected $3"
}

# Keep the live app and cache in place throughout. A new compiler process,
# private empty cache and separate output see the same input paths and bytes.
check() {
    step=$1
    local want=$2 rc=0
    mkdir "$step"
    touch -r stamp entry.cf other/leaf.cf
    if [[ -f first/leaf.cf ]]; then touch -r stamp first/leaf.cf; fi
    cp -p entry.cf other/leaf.cf "$step/"
    if [[ -f first/leaf.cf ]]; then cp -p first/leaf.cf "$step/first.cf"; fi
    timeout -k 1s 10s "$cc" "${args[@]}" --incremental "$step/cache" -o "$step/app" \
        </dev/null >"$step/clean.log" 2>&1 || rc=$?
    if [[ $want =~ ^[0-9]+$ ]]; then
        [[ $rc == 0 ]] || fail "clean compiler exited $rc (see $step/clean.log)"
        run_app "$step/app" "$step/clean.out" "$want"
    else
        diagnostics "$step/clean.log" >"$step/clean.diag"
        [[ $rc == 1 && ! -e $step/app ]] && grep -Fq "$want" "$step/clean.diag" ||
            fail "expected clean rejection '$want', got $rc (see $step/clean.log)"
    fi

    : >session.err
    printf B >&"$writer"
    expect "$rc"
    cp session.err "$step/session.log"
    diagnostics "$step/session.log" >"$step/session.diag"
    if (( rc == 0 )); then
        [[ ! -s $step/session.diag ]] || fail "unexpected diagnostic after success"
        cmp "$step/app" app || fail "executable differs from clean build"
        run_app ./app "$step/session.out" "$want"
        cmp "$step/clean.out" "$step/session.out" || fail "program output differs"
        cp cache/build.manifest "$step/manifest"
        last=$step
    else
        diff -u "$step/clean.diag" "$step/session.diag" || fail "diagnostics differ"
        [[ -x app ]] && cmp "$last/app" app || fail "rejection damaged last executable"
        cmp "$last/manifest" cache/build.manifest || fail "rejection changed manifest"
    fi
    # A bad named import fails before the parser runs. All other edits
    # must reach it once, with no full source buffer or speculative retry.
    if grep -q '^timing: retry' "$step/session.log"; then fail "unexpected retry"; fi
    if [[ $step != dependency-rename ]]; then
        for log in "$step"/{clean,session}.log; do
            [[ $(grep -c '^module AST:' "$log") == 1 ]] &&
                grep -Eq '^module AST: [0-9]+ parsed, [0-9]+ reused, [0-9]+ context, 0 flat bytes$' "$log" ||
                fail "unexpected module parsing in $log"
        done
    fi
    case $step in
        entry-body|print-substring|print-identifier|private-prefix-reuse)
            grep -q '^module AST: 1 parsed, 1 reused,' "$step/session.log" || fail "import tree not reused" ;;
    esac
    echo "ok $step ($want)"
}

# A body large enough for projection. Same-size edits also retain mtimes.
leaf() {
    local i
    {
        printf 'def value() -> int:\n    let x = %s\n' "$1"
        for ((i=0; i<18; i++)); do echo '    x += 1'; done
        echo '    return x'
        echo 'def spare() -> int: return 7'
        if [[ -n ${2:-} ]]; then echo "def $2() -> int: return 9"; fi
    } >other/leaf.cf
}

entry() {
    printf '%s\n' "$imports" "$defs" 'def main() -> int:' "    $1" >entry.cf
}

mkdir -p first other library/std/src
: >stamp
cat >library/std/src/std.cf <<'COFFEE'
from libc import write of c
def print(n: int) -> int:
    write(1, "std", 3)
    return n + 5
COFFEE
leaf 12
imports='import leaf as lib'
defs=
entry 'return lib.value() + 1'
coproc SESSION { exec timeout -k 1s 90s "$cc" --session "${args[@]}" --incremental cache -o app 2>>session.err; }
worker=$!
writer=${SESSION[1]}
exec {reader}<&"${SESSION[0]}"
expect R
check cold 31
entry 'return lib.value() + 2'
check warm 32
entry 'return lib.value() + 3'
check entry-body 33

# Substrings, ordinary names and free calls have different binding rules.
entry $'let printer = 4\n    return lib.value() + printer'
check print-substring 34
entry $'let print = 6\n    return lib.value() + print'
check print-identifier 36
entry $'let __cfm_reserved = 2\n    return lib.value() + __cfm_reserved'
check private-prefix 32
entry $'let __cfm_reserved = 3\n    return lib.value() + __cfm_reserved'
check private-prefix-edit 33
entry $'let __cfm_reserved = 5\n    return lib.value() + __cfm_reserved'
check private-prefix-reuse 35
entry 'return lib.value() + 4'
check private-prefix-drop 34
defs='def sprint() -> int: return 7'
entry 'return lib.value() + sprint()'
check print-suffix 37
defs=
# The baseline lexer rejects non-ASCII names. Compare every reported location.
entry $'let 打印 = 6\n    return lib.value() + 打印'
check unicode-identifier 'parse error'
entry 'return print(lib.value())'
check implicit-print 35
printf std >expected.out
cmp expected.out implicit-print/session.out || fail "implicit print did not call std"
defs='def print(n: int) -> int: return n + 8'
entry 'return print(lib.value())'
check explicit-print 38
[[ ! -s explicit-print/session.out ]] || fail "local print called std"
defs=
entry 'return print(lib.value())'
check restore-print 35
entry 'return lib.value() + 4'
check drop-print 34
entry 'return lib.value() + 5'
check rewarm 35

defs='def extra() -> int: return 2'
entry 'return lib.value() + extra()'
check add-entry 32
defs='def bonus() -> int: return 3'
entry 'return lib.value() + bonus()'
check rename-entry 33
imports=$'import leaf as dep\nfrom leaf import value as pick'
check_expr='return dep.value() + pick() + bonus()'
entry "$check_expr"
check aliases 63
imports=$'import leaf as dep\nfrom leaf import spare as pick'
entry "$check_expr"
check retarget-alias 40
leaf 13
check dependency-body 41
leaf 13 third
check dependency-add 41
imports=$'import leaf as dep\nfrom leaf import third as pick'
entry "$check_expr"
check use-new-declaration 43
leaf 13 other
check dependency-rename "has no declaration 'third'"
imports=$'import leaf as dep\nfrom leaf import other as pick'
entry "$check_expr"
check repair-alias 43

# Same width and mtime, but a previously missing earlier search hit wins.
sed 's/x = 13/x = 23/' other/leaf.cf >first/leaf.cf
[[ $(stat -c %s first/leaf.cf) == "$(stat -c %s other/leaf.cf)" ]] || fail "shadow size"
check shadow-path 53
mv first/leaf.cf shadow-path/removed.cf
check unshadow-path 43
entry $'let temp = pick() + 1\n    return dep.value() + pick()'
check before-shadow 40
entry $'let pick = pick() + 1\n    return dep.value() + (pick)'
[[ $(stat -c %s entry.cf) == "$(stat -c %s before-shadow/entry.cf)" ]] || fail "local size"
check shadow-local 41

# Damage an existing view in place without changing its size, then tear
# the plan. Edit live source each time so a valid app cannot mask damage.
[[ -s cache/imports.view ]] || fail "missing import view"
cp cache/imports.view intact.view
printf '!' | dd of=cache/imports.view conv=notrunc status=none
if cmp -s intact.view cache/imports.view; then fail "view unchanged"; fi
cp cache/imports.view damaged.view
entry 'return dep.value() + pick() + 2'
check damage-view 42
[[ -s cache/imports.view ]] || fail "missing repaired view"
if cmp -s damaged.view cache/imports.view; then fail "view not republished"; fi
[[ -s cache/imports.plan ]] || fail "missing import plan"
printf torn >cache/imports.plan
entry 'return dep.value() + pick() + 3'
check damage-plan 43
[[ $(stat -c %s cache/imports.plan) -gt 4 ]] || fail "plan not republished"
entry 'return dep.value() + pick() + 5'
check after-damage 45

entry 'return dep.value() + missing + pick()'
check entry-error 'scope error E200'
grep -Fq '  |     return dep.value() + missing + pick()' entry-error/session.diag &&
    grep -Fq '^ column 26' entry-error/session.diag || fail "lost original alias column"
entry 'return dep.value() + pick() + 4'
check entry-repair 44
leaf lost other
check dependency-error 'scope error E200'
leaf 14 other
check dependency-repair 45

step=shutdown
printf Q >&"$writer"
expect EOF
wait "$worker" || fail "worker exited with an error"
worker=
exec {reader}<&-
echo 'PASS module edits, clean equivalence, diagnostics and recovery in one session'
