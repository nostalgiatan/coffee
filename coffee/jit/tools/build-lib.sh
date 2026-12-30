#!/bin/sh
# Linux. Usage: build-lib.sh <coffee2> <out dir>
set -eu
C=$(realpath "${1:?path of coffee2}"); O=${2:?out dir}
D=$(cd "$(dirname "$0")/.." && pwd); R=$D/..
mkdir -p "$O"
work=$(mktemp -d "$O/build.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
compile() {
    "$C" "$1/embed.cf" ${3:+"$3"} -I "$1" -I "$D/src" -I "$R/ld/src" -I "$R/driver/src" -I "$R/ir/src" -I "$R/own/src" -I "$R/types/src" -I "$R/sema/src" -I "$R/parser/src" -I "$R/lexer/src" -j 1 --emit-obj --pic -o "$2"
}

# The packaged entry includes the batch API, with a platform-specific
# thread entry beside it. The standalone .o needs no libc or pthreads.
printf 'from batch import *\n' > "$work/embed.cf"
cat "$D/src/embed.cf" >> "$work/embed.cf"
cp "$D/src/embed_core.cf" "$D/src/batch.cf" "$D/src/embed_gate.cf" "$D/native/batch_gate.cf" "$D/native/native_threads.cfc" "$work/"
cp "$D/src/lazy.cf" "$work/"
compile "$work" "$work/static.o"
cc -c "$D/native/thread.S" -o "$work/thread.o"
cc -nostdlib -r "$work/static.o" "$work/thread.o" -o "$work/cfjit.o"
"${OBJCOPY:-objcopy}" --localize-hidden --localize-symbol=cfjit_materialize "$work/cfjit.o"

# Select the POSIX gate beside the entry file. Localize the combined
# object so even static hosts see only the public c def functions.
cp "$D/posix/batch_gate.cf" "$D/posix/embed_gate.cf" "$D/posix/jit_posix.cfc" "$D/posix/worker_client.cf" "$work/"
cp "$D/native/lazy_gate.cf" "$D/native/lazy_dispatch.cfc" "$work/"
cp "$D/src/lazy_cache.cf" "$D/posix/cache_gate.cf" "$D/posix/cache_io.cfc" "$work/"
cp "$D/native/say.cf" "$D/native/source_diag.cfc" "$work/"
printf 'from source_front import *\n' >> "$work/embed.cf"
features=cfjit.source
if [ "${3:-}" = --trace-load ]; then
    features=cfjit.source,cfjit.loadtrace
fi
compile "$work" "$work/core.o" "--features=$features"
# A cache entry must match this exact embedded compiler, including the
# serializer, verification and native adapter. Avoid path-dependent IDs.
cache_id=$(cat "$work/core.o" "$D/posix/jit_posix.c" "$D/posix/unit_cache.h" "$D/native/lazy_dispatch.h" "$D/native/scope_dispatch.h" "$D/native/source_diag.h" "$D/native/f64_dispatch.h" | sha256sum)
cache_id=${cache_id%% *}
cc -O2 -fPIC -fvisibility=hidden -pthread -DCFJIT_UNIT_CACHE_TOOL="\"$cache_id\"" -c "$D/posix/jit_posix.c" -o "$work/gate.o"
cc -fPIC -fvisibility=hidden -pthread -c "$D/posix/spawn.c" -o "$work/spawn.o"
cc -nostdlib -r "$work/core.o" "$work/gate.o" "$work/spawn.o" -o "$work/threaded.o"
"${OBJCOPY:-objcopy}" --localize-hidden "$work/threaded.o"
# Only the shared library needs the private finalizer in unload.c.
cc -fPIC -pthread -shared -Wl,-z,defs -o "$work/libcfjit.so" "$work/threaded.o" "$D/posix/unload.c"
"${OBJCOPY:-objcopy}" --localize-symbol=cfjit_release_globals "$work/threaded.o"
ar rcs "$work/libcfjit.a" "$work/threaded.o"
mv "$work/cfjit.o" "$work/libcfjit.a" "$work/libcfjit.so" "$O/"
cp "$D/include/cfjit.h" "$D/include/cfjit.cfc" "$O/"
