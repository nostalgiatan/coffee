#!/usr/bin/env bash
# Linux x86-64. Instrument only a private copy of the static runtime.
# Counters include calloc via malloc. Inline copies and kernel traffic
# are outside these measurements. No timing samples come from this run.
set -euo pipefail
unset CDPATH
export LC_ALL=C
if [[ $# -lt 2 || $# -gt 3 || $(uname -sm) != "Linux x86_64" ]]; then
    echo "usage: $0 COMPILER SCRATCH [COMPILER_SOURCE_ROOT]" >&2
    exit 2
fi
cc=$(realpath -- "$(command -v -- "$1")")
mkdir -p -- "$2"
d=$(mktemp -d "$(realpath -- "$2")/allocations.XXXXXXXX")
export TMPDIR="$d" TMP="$d" TEMP="$d"
echo "Results in $d"
cd "$(dirname "$0")/../../.."
source_root=$(realpath -- "${3:-$PWD}")
for pkg in driver ir ld own types sema parser lexer; do
    cp -L --parents "coffee/$pkg/src/"*.cf "$d/"
done
cd "$d"
opts=(-j 1 --static --verify)
args=()
for pkg in driver ir ld own types sema parser lexer; do
    opts+=(-I "$source_root/coffee/$pkg/src")
    args+=(-I "coffee/$pkg/src")
done
main=$source_root/coffee/driver/src/main.cf
rt=$source_root/coffee/rt/src
# Four pairs of 64-bit counters in a separate page. The compiler writes
# a cumulative snapshot on fd 3 before each --time line on fd 1.
{
    sed '/^# @split/,$d' "$rt/min.cf"
    sed '/^# @split/,$d' "$rt/os_linux_x86_64.cf"
    cat <<'CF'
let sample_page: int = 0

def count_bytes(k: int, n: int) -> void:
    if sample_page == 0:
        sample_page = cf_mmap(4096)
    let a = sample_page + 16 * k
    poke64(a as object, peek64(a as object) + 1)
    poke64((a + 8) as object, peek64((a + 8) as object) + n)
CF
    sed -e '1,/^# @split/d' -e '/^c def malloc(/a\    count_bytes(0, n)' \
        -e '/^c def memcpy(/a\    count_bytes(1, n)' \
        -e '/^c def memmove(/a\    count_bytes(2, n)' \
        -e '/^c def calloc(/,/^    let d = int(p)$/ { /^    let d = int(p)$/a\    count_bytes(3, total)
        }' "$rt/min.cf"
    sed -e '1,/^# @split/d' -e '/^c def write(/a\    if int(fd) == 1:\n        syscall(1, 3, sample_page, 64)' "$rt/os_linux_x86_64.cf"
} > sample.cf
test "$(grep -c '    count_bytes(' sample.cf)" = 4
sed 's@let mrt = min_rt_text()@let mrt = txt_str(\&read_file(\&txt_of("sample.cf")))@' "$main" > builder.cf
sed 's/^    return build_request()$/    let rc = build_request()\n    say("finish\\n")\n    return rc/' "$main" > measured.cf
grep -Fq '"sample.cf"' builder.cf
grep -Fq 'say("finish\n")' measured.cf
"$cc" builder.cf "${opts[@]}" -o builder
./builder measured.cf "${opts[@]}" -o measured
./measured coffee/driver/src/main.cf "${args[@]}" --time -j 1 --verify -o output > phases.log 3> counts.bin
# Compare the generated executable to the uninstrumented compiler built
# from the same sources, even if COMPILER is an earlier bootstrap seed.
"$cc" "$main" "${opts[@]}" -o plain
./plain coffee/driver/src/main.cf "${args[@]}" -j 1 --verify -o reference
cmp reference output
od -An -v -tu8 -w64 counts.bin | awk '
    BEGIN { OFS="\t"; print "phase","malloc_n","malloc_B","memcpy_n","memcpy_B","memmove_n","memmove_B","rezero_n","rezero_B" }
    { if (NF!=8 || (getline line < "phases.log")!=1) exit 1
      sub(/^ +/, "", line); split(line,f," "); printf "%s", f[1]
      for (i=1;i<=8;i++) { printf "\t%.0f", $i-prev[i]; prev[i]=$i }
      print "" }
    END { if (f[1]!="finish" || prev[1]<=0 || prev[3]<=0) exit 1
          printf "total"; for (i=1;i<=8;i++) printf "\t%.0f", prev[i]; print "" }
' > allocations.tsv
cat allocations.tsv
