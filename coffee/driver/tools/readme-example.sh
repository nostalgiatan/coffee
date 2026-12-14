#!/usr/bin/env bash
# Compile the first README example and compare the documented output.
set -euo pipefail
compiler=$(realpath "${1:?usage: readme-example.sh COFFEE2}")
cd "$(dirname "$0")/../../.."
mkdir -p target
work=$(mktemp -d "$PWD/target/readme.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
block() {
    awk -v kind="$1" '
        $0 == "```" kind {printing=1; next}
        printing && $0 == "```" {closed=1; exit}
        printing {print}
        END {if (!closed) exit 1}
    ' "$2"
}
for kind in coffee text; do
    block "$kind" README.md > "$work/$kind"
    test -s "$work/$kind"
    block "$kind" README.zh-CN.md | cmp - "$work/$kind"
done
cp "$work/coffee" "$work/job.cf"
"$compiler" "$work/job.cf" -I library/std/src -o "$work/job"
"$work/job" > "$work/output"
cmp "$work/text" "$work/output"

# Confirm the rejected use after the ownership transfer in the same example.
sed '/^    run(job)$/a\    show(job)' "$work/job.cf" > "$work/invalid.cf"
if "$compiler" "$work/invalid.cf" -I library/std/src -o "$work/invalid" > "$work/log" 2>&1; then
    echo "Unexpected success for the invalid ownership example" >&2
    exit 1
fi
grep -F 'ownership finding E302' "$work/log"
echo 'README output and ownership checks passed'
