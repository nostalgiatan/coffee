#!/usr/bin/env bash
# Usage: loopback.sh WORK [wine] PATH/TO/cfserver[.exe]
# Restrict the client and server to a kernel-selected local port.
set -euo pipefail
work=$(mktemp -d "$1/cfserver.XXXXXXXX")
shift
export TMPDIR="$work" TMP="$work" TEMP="$work"
for test in health binary duplicate; do
    line=
    log=$work/$test.log
    timeout 35 "$@" --port 0 --once >"$log" &
    server=$!
    for ((i=0; i<600; ++i)); do
        if [[ -s $log ]] && read -r line <"$log"; then break; fi
        kill -0 "$server" 2>/dev/null || { wait "$server"; exit 1; }
        sleep 0.05
    done
    [[ $line =~ ^Listening\ on\ http://127\.0\.0\.1:([1-9][0-9]{0,4})$ ]]
    port=${BASH_REMATCH[1]}
    exec 3<>"/dev/tcp/127.0.0.1/$port"
    case "$test" in
        health)
            printf 'GET /health HTTP/1.1\r\nHost: localhost\r\n\r\n' >&3
            printf 'HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: 3\r\nConnection: close\r\n\r\nok\n' >"$work/expected"
            ;;
        binary)
            printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 5\r\n\r' >&3
            printf '\nA\0\032\nB' >&3
            printf 'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 5\r\nConnection: close\r\n\r\nA\0\032\nB' >"$work/expected"
            ;;
        duplicate)
            printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\nContent-Length: 0\r\n\r\n' >&3
            printf 'HTTP/1.1 400 Bad Request\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: 12\r\nConnection: close\r\n\r\nBad Request\n' >"$work/expected"
            ;;
    esac
    timeout 10 cat <&3 >"$work/actual"
    exec 3>&-
    wait "$server"
    cmp "$work/expected" "$work/actual"
    echo "$test ok"
done
