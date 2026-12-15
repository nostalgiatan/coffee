#!/usr/bin/env bash
# Linux. Keep the live cache, cold builds and logs under a private scratch dir.
set -euo pipefail
unset CDPATH
export LC_ALL=C
ulimit -c 0
if [[ $# != 2 || -z ${1:-} || -z ${2:-} ]]; then
    echo "usage: $0 COMPILER SCRATCH" >&2
    exit 2
fi
cc=$1
if [[ $cc != */* && ! -f $cc ]]; then cc=$(command -v "$cc" || :); fi
[[ -f $cc && -x $cc ]] || { echo "not executable: $1" >&2; exit 2; }
[[ $cc == /* ]] || cc=$PWD/$cc
mkdir -p -- "$2"
cd -P -- "$2"
run=$(mktemp -d "$PWD/module-repair.XXXXXXXX")
cd "$run"
export TMPDIR=$run TMP=$run TEMP=$run
echo "work=$run"
args=(entry.cf -I first -I other --static --function-units --verify --time -j 1)
total=0
printf 'step\tfull_parse\twithout_ownership\n' >retries.tsv

fail() {
    echo "FAIL $step: $* (see $run)" >&2
    exit 1
}

check() {
    step=$1
    local want=$2 mode cache app log rc full own
    mkdir "$step"
    for mode in cold live; do
        cache=$step/cache
        app=$step/app
        if [[ $mode == live ]]; then cache=cache; app=./app; fi
        log=$step/$mode.log
        rc=0
        timeout -k 1s 15s "$cc" "${args[@]}" --incremental "$cache" -o "$app" >"$log" 2>&1 || rc=$?
        if [[ $mode == live ]]; then
            full=$(grep -cx 'timing: retry with full parse' "$log" || :)
            own=$(grep -cx 'timing: retry without ownership reuse' "$log" || :)
            printf '%s\t%d\t%d\n' "$step" "$full" "$own" >>retries.tsv
            total=$((total + full + own))
        fi
        if [[ $want == E400 ]]; then
            [[ $rc == 1 ]] && grep -Fxq 'entry.cf:4: ownership finding E400' "$log" ||
                fail "$mode expected E400, compiler rc=$rc"
            grep -E 'entry.cf:[0-9]+:|ownership finding|^  \|' "$log" >"$step/$mode.diag"
        else
            [[ $rc == 0 && -x $app ]] || fail "$mode compiler rc=$rc"
            rc=0
            timeout -k 1s 3s "$app" >"$step/$mode.out" 2>&1 || rc=$?
            [[ $rc == "$want" ]] || fail "$mode app rc=$rc expected $want"
        fi
    done
    if [[ $want == E400 ]]; then
        diff -u "$step"/{cold,live}.diag || fail "diagnostic mismatch"
        cmp "$last/app" app && cmp "$last/manifest" cache/build.manifest || fail "lost last good build"
    else
        cmp "$step/app" app && cmp "$step"/{cold,live}.out || fail "cold mismatch"
        cp cache/build.manifest "$step/manifest"
        last=$step
    fi
    echo "ok $step ($want) full=$full ownership=$own"
}

# Exceed the small function threshold so a body edit changes only origins.
pad='    let z = 1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1'
leaf() {
    cat >"$1/leaf.cf" <<EOF
def pick(a: &int, b: &int) -> &int:
$pad
    return $2
def bonus() -> int: return $3
EOF
}
entry() {
    cat >entry.cf <<EOF
from middle import relay, score
def borrow(x: &int) -> &int:
$pad
    return relay(x, &z)
def main() -> int:
    let x = $1
    let ${2:-extra} = score() + 1
    return *borrow(&x) + (${3:-score()})
EOF
}
mkdir first other
cat >middle.cf <<EOF
from leaf import pick, bonus
def relay(a: &int, b: &int) -> &int:
$pad
    return pick(a, b)
def score() -> int: return bonus()
EOF
leaf other a 2
entry 40
check base 42
entry 41
check warm 43
objects=(cache/leaf_*.o)
[[ ${#objects[@]} == 1 && -s ${objects[0]} ]] || fail "expected one leaf object"
mv "${objects[0]}" saved.o
entry 42
check missing-object 44
cmp saved.o "${objects[0]}" || fail "leaf object not restored"
[[ -s cache/ownership ]] || fail "missing ownership record"
printf torn >cache/ownership
entry 43
check torn-ownership 45
[[ $(stat -c %s cache/ownership) -gt 4 ]] || fail "ownership not restored"
entry 44
check recovered 46
grep -Eq "^ownership: [0-9]+ checked, [1-9][0-9]* reused," recovered/live.log || fail "no ownership reuse after repair"
entry 44 score score
check local-shadow 47
entry 44
check local-restore 46
leaf first a 7
touch -r other/leaf.cf first/leaf.cf
check shadow 51
mv first/leaf.cf shadow/removed.cf
check unshadow 46
leaf other b 2
check escape E400
check repeat E400
leaf other a 3
check repair 47
[[ $total == 0 ]] || fail "unexpected complete parse"
grep -Fq 'semantics: reopening 1 source' missing-object/live.log || fail "missing targeted recovery"
grep -Fq 'semantics: reopening 1 source' escape/live.log || fail "missing caller recovery"
echo "PASS module repair, live retries=$total"
