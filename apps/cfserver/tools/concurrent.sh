#!/usr/bin/env bash
# Usage: concurrent.sh WORK [wine] PATH/TO/cfserver[.exe]
set -euo pipefail
work=$(mktemp -d "$1/cfserver-concurrent.XXXXXXXX")
shift
export TMPDIR="$work" TMP="$work" TEMP="$work"
timeout -k 3 50 "$@" --port 0 >"$work/server.log" &
server=$!
cleanup() {
    kill "$server" 2>/dev/null || true
    wait "$server" 2>/dev/null || true
}
trap cleanup EXIT

line=
for ((i=0; i<600; ++i)); do
    if [[ -s $work/server.log ]] && read -r line <"$work/server.log"; then break; fi
    kill -0 "$server" 2>/dev/null || { wait "$server"; exit 1; }
    sleep 0.05
done
[[ ${line%$'\r'} =~ ^Listening\ on\ http://127\.0\.0\.1:([1-9][0-9]{0,4})$ ]]
port=${BASH_REMATCH[1]}
((port <= 65535))
addr=/dev/tcp/127.0.0.1/$port

printf 'HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: 3\r\nConnection: close\r\n\r\nok\n' >"$work/ok"
health() {
    exec 4<>"$addr"
    printf 'GET /health HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n' >&4
    timeout 2 cat <&4 >"$work/health"
    exec 4>&-
    cmp "$work/ok" "$work/health"
}

# Hold back the last bytes until the later GET has finished.
exec 3<>"$addr"
printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Length: 5\r\n\r\nA' >&3
health
printf '\0\032\nB' >&3
timeout 2 cat <&3 >"$work/echo"
exec 3>&-
printf 'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 5\r\nConnection: close\r\n\r\nA\0\032\nB' >"$work/expected"
cmp "$work/expected" "$work/echo"
echo 'concurrent GET and fragmented echo ok'

# Abandon more requests than there are slots. The next client must still
# receive its own reply, even when a descriptor number is recycled.
for ((i=0; i<40; ++i)); do
    exec 3<>"$addr"
    printf 'GET / HTTP/1.1\r\nHost: ' >&3
    exec 3>&-
done
health
echo 'disconnect and reuse ok'

# Fill all slots with distinct incomplete requests. Complete them in reverse
# order so a descriptor mix-up, a serial accept loop or a lost slot fails.
clients=()
for ((i=0; i<32; ++i)); do
    exec {fd}<>"$addr"
    clients+=("$fd")
    printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Length: 3\r\n\r\n%02d' "$i" >&"$fd"
done
for ((i=31; i>=0; --i)); do
    fd=${clients[i]}
    printf '!' >&"$fd"
    timeout 2 cat <&"$fd" >"$work/slot"
    exec {fd}>&-
    printf 'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 3\r\nConnection: close\r\n\r\n%02d!' "$i" >"$work/expected"
    cmp "$work/expected" "$work/slot"
done
health
echo 'all 32 slots and reverse completion ok'

# Check a response larger than the 1 MiB body, including its last byte.
exec 3<>"$addr"
printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Length: 1048576\r\n\r\n' >&3
head -c 1048575 /dev/zero >"$work/body"
printf 'Z' >>"$work/body"
cat "$work/body" >&3
health
timeout 4 cat <&3 >"$work/large"
exec 3>&-
printf 'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 1048576\r\nConnection: close\r\n\r\n' >"$work/expected"
cat "$work/body" >>"$work/expected"
cmp "$work/expected" "$work/large"
echo 'large binary echo ok'

# A late fragment must not extend the original five-second request budget.
exec 3<>"$addr"
printf 'GET /' >&3
if read -r -t 4 -u 3 line; then
    echo "unexpected early response: $line" >&2
    exit 1
else
    [[ $? -gt 128 ]]  # Read timeout, not early EOF.
fi
printf 'health' >&3
timeout 2.5 cat <&3 >"$work/expired"
exec 3>&-
[[ ! -s $work/expired ]]
health
echo 'request deadline and recovery ok'
