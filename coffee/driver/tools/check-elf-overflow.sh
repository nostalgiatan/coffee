#!/usr/bin/env bash
# Linux x86-64, same arguments as check-dev-link.sh. Keeps logs for inspection.
set -euo pipefail
export LC_ALL=C
unset CDPATH
ulimit -c 0
if [[ $# != 2 || $1 != /* || $2 != /* || ! -x $1 || ! -f $1 ]]; then
    echo "usage: $0 /absolute/compiler /absolute/scratch" >&2
    exit 2
fi
cc=$1
mkdir -p -- "$2"
cd -- "$(mktemp -d "$2/elf-overflow.XXXXXXXX")"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
echo "work=$PWD"
args=(entry.cf --incremental cache --function-units --dev-link --static --verify --time -j 1 -o app)
failures=0
problem() {
    echo "FAIL $step $*" >&2
    failures=$((failures+1))
}

# Keep the same external symbol and relocation count, moving the call site.
fixture() {
    local i
    cat <<'EOF'
def bump(x: int) -> int:
    return x + 1

def edit(x: int) -> int:
EOF
    for ((i=0; i<$1; i++)); do echo '    x = (x + 3) ^ 1'; done
    cat <<'EOF'
    return bump(x)

def finish(x: int) -> int:
    return (x % 97) * 2

def main() -> int:
    return finish(edit(10))
EOF
}

# Stripped ELF. Disassemble only reachable routines, starting at e_entry.
calls() {
    objdump -D -b binary -m i386:x86-64 --adjust-vma="$base" \
        --start-address="$1" --stop-address="$(($1+$2))" app |
        awk '/call[[:space:]]+0x/ {print $NF}'
}
symbol_size() {
    local hex
    hex=$(awk -v name="$1" '$3=="T" && $4==name {print $2}' symbols)
    echo "$((16#$hex))"
}
stable() {
    local offset=$(($2-base))
    cmp -s -i "$offset" -n "$(symbol_size "$1")" cold.elf app ||
        problem "$1 changed at $2"
}

previous=-1
check() {
    local step=$1 n=$2 rc=0 bytes rel start load addr
    local want=$(( (11+2*n)%97*2 ))
    if [[ $step != hot ]]; then fixture "$n" >entry.cf; fi
    if ! "$cc" "${args[@]}" >"$step.log" 2>&1; then cat "$step.log" >&2; exit 1; fi
    timeout -k 1s 3s ./app || rc=$?
    echo "$step exit=$rc expected=$want"
    [[ $rc == "$want" ]] || problem "runtime"
    grep -E 'incremental:|replayed|manifest hit|^ +link ' "$step.log" || problem "missing timing"
    if [[ $step == hot ]]; then
        grep -Fq '0 compiled, 4 reused (manifest hit)' "$step.log" || problem "manifest"
        cmp -s regrow.elf app || problem "hot output"
    else
        nm -S cache/entry*.o cache/fn*.o >symbols
        bytes=$(symbol_size edit)
        rel=$(readelf -rW cache/fn*.o | awk '/R_X86_64_.* +bump / {print $1}')
        echo "edit bytes=$bytes bump relocation=$rel"
        [[ $rel =~ ^[[:xdigit:]]+$ && $rel != "$previous" ]] || problem "call relocation"
        previous=$rel
        if [[ $step == grow || $step == regrow ]]; then
            ((bytes >= 200 && bytes < 1000)) || problem "expected overflow"
        else
            ((bytes < 128)) || problem "expected small body"
        fi
        if [[ $step != cold ]]; then
            grep -Fq '1 compiled, 3 reused' "$step.log" || problem "unit reuse"
            grep -Fq 'replayed static link (one object)' "$step.log" || problem "no local replay"
        fi
    fi
    start=$(readelf -h app | awk '/Entry point address/ {print $NF}')
    read -r load addr <<<"$(readelf -lW app | awk '$1=="LOAD" && / R E / {print $3, $2; exit}')"
    load=$((load-addr))
    if [[ $step == cold ]]; then
        cp app cold.elf
        base=$load
        main=$(calls "$start" 25)
        read -r edit finish <<<"$(calls "$main" "$(symbol_size main)" | paste -sd ' ')"
        bump=$(calls "$edit" "$bytes")
        echo "main=$main edit=$edit bump=$bump finish=$finish"
        [[ $main && $edit && $finish && $bump ]] || exit 1
    else
        [[ $base == "$load" && $(calls "$start" 25) == "$main" ]] || problem "main entry"
        stable main "$main" # Includes both rel32 targets, including edit's original entry.
        stable bump "$bump"
        stable finish "$finish"
        if [[ $step == grow || $step == regrow ]]; then
            [[ $(od -An -tx1 -j "$((edit-base))" -N1 app) == *e9 ]] || problem "missing rel32 jump"
        fi
    fi
    if [[ $step == regrow ]]; then cp app regrow.elf; fi
}
check cold 1
check grow 24
check shrink 3
check regrow 56
check hot 56
((failures == 0)) || exit 1
echo "PASS elf-overflow"
