#!/usr/bin/env bash
# Linux: check-dev-link.sh /absolute/compiler /absolute/scratch
set -euo pipefail
export LC_ALL=C
unset CDPATH
ulimit -c 0
if [[ $# != 2 || $1 != /* || $2 != /* || ! -f $1 || ! -x $1 ]]; then
    echo "usage: check-dev-link.sh /absolute/compiler /absolute/scratch" >&2
    exit 2
fi
cc=$1
mkdir -p -- "$2"
run=$(mktemp -d "$2/dev-link.XXXXXXXX")
cd -- "$run"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
echo "work=$PWD"
args=(entry.cf --incremental cache --function-units -j 1 --static --verify --time -o app)

# Only edit's body changes. Each extra call adds code and a relocation.
source_for() {
    local i
    cat <<'EOF'
def bump(x: int) -> int:
    return x + 1

def edit(x: int) -> int:
EOF
    for ((i=1; i<$1; i++)); do
        echo '    x = bump(x)'
    done
    cat <<'EOF'
    return bump(x)

def finish(x: int) -> int:
    return (x % 97) * 2

def main() -> int:
    return finish(edit(10))
EOF
}

check() {
    local step=$1 want=$2 rc=0
    shift 2
    echo "checking $step"
    if ! "$cc" "${args[@]}" "$@" >"$step.log" 2>&1; then
        cat "$step.log" >&2
        exit 1
    fi
    timeout -k 1s 3s ./app || rc=$?
    if [[ $rc != "$want" ]]; then
        echo "FAIL $step: app exited $rc, expected $want" >&2
        exit 1
    fi
}

# Change only the mode, keeping even the source timestamp intact.
switch_mode() {
    check "$@"
    if grep -Eq 'manifest hit|reused static output|replayed static link' "$1.log"; then
        echo "FAIL $1: reused previous mode's link" >&2
        exit 1
    fi
}

source_for 1 >entry.cf
check default 22
source_for 2 >entry.cf
check default-grow 24
switch_mode to-dev 24 --dev-link
check dev-hot 24 --dev-link
source_for 3 >entry.cf
check grow 26 --dev-link
source_for 1 >entry.cf
check shrink 22 --dev-link
source_for 515 >entry.cf
check overflow 80 --dev-link
for step in grow shrink overflow; do
    grep -F 'replayed static link (one object)' "$step.log"
done
check overflow-hot 80 --dev-link
switch_mode to-default 80
check default-hot 80
# Keep relocation records unchanged. These edits change instruction
# length and exercise the actual development slot rather than relinking.
for n in 1 2 3 1 39; do
    {
        echo 'def edit(x: int) -> int:'
        for ((i=0; i<n; i++)); do echo '    x = (x + 3) ^ 1'; done
        printf '    return x\ndef main() -> int:\n    return edit(10)\n'
    } > entry.cf
    check "slot-$n" "$((10 + n * 2))" --dev-link
    if [[ $n != 1 || -f slot-3.log ]]; then
        grep -F 'replayed static link (one object)' "slot-$n.log"
    fi
done
echo "PASS dev-link"
