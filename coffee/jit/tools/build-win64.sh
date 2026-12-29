#!/usr/bin/env bash
# Linux host. Build the x86-64 Windows trusted JIT library and worker CLI.
set -euo pipefail
C=$(realpath "${1:?path to coffee2}")
O=${2:?output directory}
D=$(cd -- "$(dirname -- "$0")/.." && pwd)
R=$D/..
P=$R/platform/windows
mkdir -p -- "$O"
work=$(mktemp -d "$O/build.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"

# Coffee searches beside each importer first. Stage complete source files so
# the Win32 platform and thread gates replace only their Linux counterparts.
cp "$D/src/"{embed_core,embed_owner,embed_config,loader,batch,lazy}.cf "$work/"
cp "$D/windows/"{library.cf,windows_entry.cf,embed_gate.cf,batch_gate.cf,jit_win.cfc} "$work/"
cp "$D/native/"{lazy_gate.cf,lazy_dispatch.cfc} "$work/"
cp "$P/"{image_host.cf,kernel32.cfc} "$work/"
inc=(-I "$work" -I "$P" -I "$D/src" -I "$R/ld/src" -I "$R/driver/src" \
    -I "$R/ir/src" -I "$R/own/src" -I "$R/types/src" -I "$R/sema/src" \
    -I "$R/parser/src" -I "$R/lexer/src" --target=x86_64-windows -j 1 --verify --emit-obj)
mkdir "$work/frontend"
cp "$D/native/"{say.cf,source_diag.cfc,stage_time.cf} "$R/ir/src/drive.cf" "$work/frontend/"
"$C" "$work/library.cf" -I "$work/frontend" --features=cfjit.source "${inc[@]}" -o "$work/core.obj"
cc=(x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2)
objects=("$work/core.obj")
for unit in gates worker_client jobs_win snapshot; do
    member="$work/${unit/worker_client/worker}.obj"
    "${cc[@]}" -c "$D/windows/$unit.c" -o "$member"
    objects+=("$member")
done
if [[ -n ${3:-} ]]; then
    "$3" --archive -o "$O/libcfjit-static.a" "${objects[@]}"
fi
"${cc[@]}" -shared -static "${objects[@]}" "$D/windows/cfjit.def" \
    -Wl,--no-insert-timestamp,--out-implib,"$work/libcfjit.dll.a" -o "$work/cfjit.dll"
# The scope token uses thread-local storage. MinGW can lower TLS to
# libgcc helpers, which must not require a separate compiler installation.
x86_64-w64-mingw32-objdump -p "$work/cfjit.dll" | awk '
    /DLL Name:/ {print; if (tolower($3) ~ /^lib(gcc|winpthread|stdc)/) bad=1}
    END {exit bad}'
"$C" "$D/windows/main.cf" "${inc[@]}" -o "$work/main.obj"
x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 \
    "$work/main.obj" "$P/host.c" "$D/windows/process.c" \
    -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd,--wrap,remove \
    -Wl,--stack,33554432,--no-insert-timestamp -lshell32 -o "$work/cfjit.exe"
# Select only declarations actually available in this DLL.
awk 'NR == FNR { if ($1 ~ /^cfjit_/) exports[$1] = 1; next }
     $1 == "c" && $2 == "def" {
         name = $3
         sub(/[(].*/, "", name)
         if (name in exports) { print; delete exports[name] }
     }
     END { for (name in exports) exit 1 }' \
    "$D/windows/cfjit.def" "$D/include/cfjit.cfc" > "$work/cfjit.cfc"
mv "$work/cfjit.cfc" "$work/cfjit.exe" "$work/cfjit.dll" "$work/libcfjit.dll.a" "$O/"
cp "$D/include/cfjit.h" "$O/"
