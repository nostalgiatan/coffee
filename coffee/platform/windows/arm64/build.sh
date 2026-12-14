#!/usr/bin/env bash
# Linux: build.sh OUT [tea|cflsp|coffee2 ...]
set -euo pipefail
p=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$p/../.." && pwd)
mkdir -p -- "${1:?usage: build.sh OUT [tea|cflsp|coffee2 ...]}"
out=$(cd "$1" && pwd)
shift
if (( !$# )); then set -- tea cflsp coffee2; fi
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"

# Replace only the tool I/O adapter. Sibling imports precede -I.
cp -R "$root/ir/src" "$stage/ir"
cp "$p/arm64/host_io.cf" "$stage/ir/"

for tool in "$@"; do
    src=$(mktemp -d "$stage/src.XXXXXXXX")
    # Source-local modules take precedence over include paths.
    case "$tool" in
        tea)
            cp "$root/tea/src/"{deps,cmd_fmt,cmd_pack,cmd_update,pack_deps}.cf \
                "$root/tea/windows/"*.cf "$root/tea/windows/tea_win.cfc" "$src/"
            inc=(-I "$src" -I "$p")
            modules=(tea driver ir lexer)
            lib="$root/../library/std/src"
            ;;
        cflsp)
            cp "$root/lsp/src/"{main,frontend}.cf "$src/"
            inc=(-I "$root/lsp/windows" -I "$p")
            modules=(lsp tea driver ir ld own types sema parser lexer)
            lib="$root/../library"
            ;;
        coffee2)
            cp "$root/driver/src/"{main,incr,scalar,wasm,wasm_module}.cf "$src/"
            sed 's/x86_64-windows/aarch64-windows/g' "$p/driver_host.cf" > "$src/driver_host.cf"
            sed -i 's/x86_64-windows/aarch64-windows/g' "$src/main.cf"
            inc=(-I "$p")
            modules=(driver ir ld own types sema parser lexer)
            lib=
            ;;
        *) echo "unknown tool: $tool" >&2; exit 2 ;;
    esac
    inc+=(-I "$p/arm64")
    for module in "${modules[@]}"; do
        if [[ -d $stage/$module ]]; then inc+=(-I "$stage/$module")
        else inc+=(-I "$root/$module/src"); fi
    done
    if [[ -n $lib ]]; then inc+=(-I "$lib"); fi
    coffee2 "$src/main.cf" "${inc[@]}" -j 1 --verify --target=aarch64-windows \
        --emit-obj -o "$stage/$tool.obj"
    mv "$stage/$tool.obj" "$out/"
done
