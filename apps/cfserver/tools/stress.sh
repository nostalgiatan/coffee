#!/usr/bin/env bash
# Use a fresh local server and a port assigned by the OS.
set -euo pipefail
dir=$(cd -- "$(dirname -- "$0")" && pwd)
bin=$(realpath "${1:?usage: stress.sh TOOL_DIR [WAVES]}")
waves=${2:-16}
mkdir -p "$dir/../../../target"
work=$(mktemp -d "$dir/../../../target/http-stress.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"
server=
cleanup() {
    if [[ -n $server ]]; then
        kill "$server" 2>/dev/null || true
        wait "$server" 2>/dev/null || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT
for file in "$dir/../src/main.cf" "$dir/stress.cf"; do
    name=$(basename "$file" .cf)
    "$bin/coffee2" "$file" -I "$dir/../../../library" -j 1 --verify --static -o "$work/$name"
done
"$work/main" --port 0 > "$work/listen" &
server=$!
for ((i=0; i<200; i++)); do
    if [[ -s $work/listen ]] && read -r line < "$work/listen"; then
        [[ $line =~ ^Listening\ on\ http://127\.0\.0\.1:([1-9][0-9]{0,4})$ ]]
        timeout 120 "$work/stress" "${BASH_REMATCH[1]}" "$waves"
        kill -0 "$server"
        exit 0
    fi
    kill -0 "$server"
    sleep 0.05
done
echo 'Timed out waiting for the loopback server' >&2
exit 1
