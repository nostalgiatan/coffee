#!/bin/sh
# Linux. Usage: build-lib.sh <coffee2> <out dir>
set -eu
C=$(realpath "${1:?path of coffee2}"); O=${2:?out dir}
D=$(cd "$(dirname "$0")/.." && pwd); R=$D/..
mkdir -p "$O"
work=$(mktemp -d "$O/build.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
compile() {
    "$C" "$1/embed.cf" -I "$1" -I "$D/src" -I "$R/ld/src" -I "$R/driver/src" -I "$R/ir/src" -I "$R/own/src" -I "$R/types/src" -I "$R/sema/src" -I "$R/parser/src" -I "$R/lexer/src" -j 1 --emit-obj --pic -o "$2"
}

# Keep the standalone .cfc + .o pair usable with --static --no-cc.
compile "$D/src" "$O/cfjit.o"
"${OBJCOPY:-objcopy}" --localize-hidden "$O/cfjit.o"

# Select the POSIX gate beside the entry file. Localize the combined
# object so even static hosts see only the public c def functions.
cp "$D/src/embed.cf" "$D/posix/embed_gate.cf" "$D/posix/jit_posix.cfc" "$work/"
compile "$work" "$work/core.o"
cc -fPIC -fvisibility=hidden -pthread -c "$D/posix/jit_posix.c" -o "$work/gate.o"
cc -nostdlib -r "$work/core.o" "$work/gate.o" -o "$work/threaded.o"
"${OBJCOPY:-objcopy}" --localize-hidden "$work/threaded.o"
ar rcs "$work/libcfjit.a" "$work/threaded.o"
cc -pthread -shared -Wl,-z,defs -o "$work/libcfjit.so" "$work/threaded.o"
mv "$work/libcfjit.a" "$work/libcfjit.so" "$O/"
cp "$D/include/cfjit.h" "$D/include/cfjit.cfc" "$O/"
