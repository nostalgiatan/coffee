#!/usr/bin/env bash
# Build the same caller and callee for each object target. Native hosts
# consume the uploaded objects. Only these independent checks need LLD.
set -euo pipefail
unset CDPATH
cc=${1:?pass a Linux coffee2 executable}
[[ $cc == /* ]] || cc="$PWD/$cc"
mkdir -p -- "${2:?pass an output directory}"
out=$(cd -- "$2" && pwd -P)
export TMPDIR="$out" TMP="$out" TEMP="$out"
cd "$(dirname "$0")/../../.."
# Generate a real indirect import for dyld on both Mac runners.
"$cc" coffee/ld/tests/test_mach_callback.cf -I coffee/ld/src -I coffee/ir/src \
    -I coffee/driver/src -I coffee/lexer/src -j 1 --verify --static -o "$out/make-callback"
(
    cd "$out"
    ./make-callback
    mv callback-False.exe callback.x86_64-macos
    mv callback-True.exe callback.aarch64-macos
)
src=coffee/driver/tests/portable
# Reuse the same portable library for every target in the native matrix.
"$cc" "$src/host.cf" --emit-lib -O0 -o "$out/host.cflib"
"$cc" "$src/boxes.cf" --emit-lib --verify -o "$out/boxes.cflib"
"$cc" "$src/parcels.cf" --emit-lib --verify -o "$out/parcels.cflib"
"$cc" "$src/switches.cf" --emit-lib --verify -o "$out/switches.cflib"
"$cc" "$src/octets.cf" --emit-lib --verify -o "$out/octets.cflib"
bash coffee/ld/tests/pe/build.sh "$cc" "$out" aarch64-windows
signed=coffee/ir/tests/portable
"$cc" "$signed/signed_fields.cf" --emit-lib --verify -o "$out/signed_fields.cflib"
"$cc" "$signed/unsigned_fields.cf" --emit-lib --verify -o "$out/unsigned_fields.cflib"
"$cc" "$signed/release_fields.cf" --emit-lib --verify -o "$out/release_fields.cflib"
for target in x86_64-macos aarch64-macos aarch64-windows \
              x86_64-freebsd aarch64-freebsd riscv64-freebsd \
              x86_64-none aarch64-none riscv64-none; do
    args=(--target="$target" -I library --emit-obj -j 1 --verify)
    case "$target" in
        *-macos|aarch64-windows)
            "$cc" "$src/wide_entry.cf" "${args[@]}" -o "$out/wide.$target.o"
            ;;
    esac
    "$cc" "$src/score.cf" "${args[@]}" -O0 -o "$out/score.$target.o"
    "$cc" "$out/host.cflib" "${args[@]}" -o "$out/host.$target.o"
    pair=("$out/score.$target.o" "$out/host.$target.o")
    case "$target" in
        *-macos|*-freebsd)
            "$cc" library/std/tests/host/clock_env.cf "${args[@]}" -o "$out/check.$target.o"
            ;;
    esac
    case "$target" in
        *-macos)
            "$cc" library/std/tests/test_rename_path.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/rename-$target"
            "$cc" library/std/tests/test_path_kind.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/kind-$target"
            "$cc" library/std/tests/test_file_size.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/size-$target"
            "$cc" library/std/tests/test_copy_file.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/copy-$target"
            "$cc" library/std/tests/test_file_modified.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/modified-$target"
            "$cc" library/std/tests/test_file_metadata.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/metadata-$target"
            "$cc" library/std/tests/test_create_dir_all.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/mkdirs-$target"
            "$cc" library/std/tests/test_file_modes.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/modes-$target"
            "$cc" library/std/tests/test_remove_file.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/remove-$target"
            "$cc" library/std/tests/test_create_dir.cf --target="$target" -I library -j 1 --verify --no-cc -o "$out/create-$target"
            "$cc" "$src/mac_calls.cf" --target="$target" --no-cc --verify -j 1 -o "$out/calls.$target"
            "$cc" "$src/box_client.cf" -I "$out/boxes.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/boxes.$target"
            "$cc" "$src/parcel_client.cf" -I "$out/parcels.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/parcels.$target"
            "$cc" "$src/switch_client.cf" -I "$out/switches.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/switches.$target"
            "$cc" "$src/octet_client.cf" -I "$out/octets.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/octets.$target"
            "$cc" "$signed/client/signed_client.cf" -I "$out/signed_fields.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/signed.$target"
            "$cc" "$signed/client/unsigned_client.cf" -I "$out/unsigned_fields.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/unsigned.$target"
            "$cc" "$signed/client/release_client.cf" -I "$out/release_fields.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/release.$target"
            "$cc" "$src/binary.cf" -I "$out/host.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/binary.$target"
            "$cc" --target="$target" --link-objects "${pair[@]}" --emit-obj -o "$out/combined.$target.o"
            "$cc" "$src/entry.cf" "${args[@]}" -o "$out/entry.$target.o"
            "$cc" --target="$target" --link-objects "$out/entry.$target.o" "${pair[@]}" --no-cc -o "$out/direct.$target"
            if "$cc" --target="$target" --link-objects "$out/entry.$target.o" --no-cc -o "$out/missing"; then
                echo 'unexpected success with unresolved symbol' >&2
                exit 1
            fi
            cpu=x86_64
            if [[ $target == aarch64-* ]]; then cpu=arm64; fi
            ld.lld -flavor darwin -arch "$cpu" -dylib -platform_version macos 11 11 \
                -o "$out/$target.dylib" "$out/combined.$target.o"
            ;;
        aarch64-windows)
            "$cc" "$src/entry.cf" "${args[@]}" -o "$out/entry.$target.o"
            "$cc" --target="$target" --link-objects "${pair[0]}" "$out/entry.$target.o" "${pair[1]}" --no-cc -o "$out/three.exe"
            if "$cc" --target="$target" --link-objects "$out/entry.$target.o" --no-cc -o "$out/unresolved.exe"; then
                echo 'unexpected PE success with unresolved symbol' >&2
                exit 1
            fi
            "$cc" "$src/binary.cf" -I "$out/host.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/binary.exe"
            "$cc" "$src/box_client.cf" -I "$out/boxes.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/boxes.exe"
            "$cc" "$src/parcel_client.cf" -I "$out/parcels.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/parcels.exe"
            "$cc" "$src/switch_client.cf" -I "$out/switches.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/switches.exe"
            "$cc" "$src/octet_client.cf" -I "$out/octets.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/octets.exe"
            "$cc" "$signed/client/signed_client.cf" -I "$out/signed_fields.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/signed.exe"
            "$cc" "$signed/client/unsigned_client.cf" -I "$out/unsigned_fields.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/unsigned.exe"
            "$cc" "$signed/client/release_client.cf" -I "$out/release_fields.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/release.exe"
            "$cc" "$src/formatter.cf" --emit-lib --verify -o "$out/formatter.cflib"
            "$cc" "$src/owned.cf" -I "$out/formatter.cflib" --target="$target" --no-cc --verify -j 1 -o "$out/owned.exe"
            ld.lld -flavor link /machine:arm64 /dll /noentry /export:score "/implib:$out/score.lib" "/out:$out/score.dll" "${pair[@]}"
            "$cc" "$src/check.cf" "${args[@]}" -o "$out/check.obj"
            # LLD can build the one-entry import library without a Windows SDK.
            printf 'LIBRARY KERNEL32.dll\nEXPORTS\n  ExitProcess\n' > "$out/kernel32.def"
            ld.lld -flavor link /lib /machine:arm64 "/def:$out/kernel32.def" "/out:$out/kernel32.lib"
            ld.lld -flavor link /machine:arm64 /nodefaultlib /subsystem:console /entry:check_score "/out:$out/check.exe" "$out/check.obj" "$out/score.lib" "$out/kernel32.lib"
            ;;
        *)
            ld.lld -static -e score -o "$out/$target.elf" "${pair[@]}"
            ;;
    esac
    echo "PASS $target"
done

cp "$src/check.c" "$out/"
# Both Mac runners use Coffee-linked programs, including Darwin socket checks.
for cpu in x86_64 aarch64; do
    for test in net net_async reactor http http_client websocket; do
        "$cc" "library/std/tests/test_$test.cf" -I library -j 1 --verify --target="$cpu-macos" --no-cc -o "$out/$test-$cpu-macos"
    done
    "$cc" library/std/tests/host/macos_net.cf -I library -j 1 --verify --target="$cpu-macos" --no-cc -o "$out/macos_net-$cpu-macos"
done
for test in reactor_timer async_match_value async_container_shapes async_owner_resume async_plain_frame async_generic_owner async_reborrow async_borrow_generic async_places tcp_loopback net_ipv6 tcp_ipv6 net_ipv6_scope tcp_ipv6_scope udp udp_ipv6 dns dns_host dns_loopback dns_cache dynlib http_dns async_index async_projection; do
    for cpu in x86_64 aarch64; do
        "$cc" "library/std/tests/test_$test.cf" -I library -j 1 --verify --target="$cpu-macos" --no-cc -o "$out/$test-$cpu-macos"
    done
    "$cc" "library/std/tests/test_$test.cf" -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/$test.exe"
done
"$cc" library/std/tests/test_rename_path.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/rename-path.o"
"$cc" library/std/tests/test_rename_path.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/rename-path.exe"
"$cc" library/std/tests/test_path_kind.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/path-kind.o"
"$cc" library/std/tests/test_path_kind.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/path-kind.exe"
"$cc" library/std/tests/test_file_size.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/file-size.o"
"$cc" library/std/tests/test_copy_file.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/copy-file.o"
"$cc" library/std/tests/test_file_modified.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/file-modified.o"
"$cc" library/std/tests/test_file_metadata.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/file-metadata.o"
"$cc" library/std/tests/test_create_dir_all.cf -I library -j 1 --verify --target=x86_64-freebsd --emit-obj -o "$out/create-dir-all.o"
"$cc" library/std/tests/test_file_size.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/file-size.exe"
"$cc" library/std/tests/test_copy_file.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/copy-file.exe"
"$cc" library/std/tests/test_file_modified.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/file-modified.exe"
"$cc" library/std/tests/test_file_metadata.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/file-metadata.exe"
"$cc" library/std/tests/test_create_dir_all.cf -I library -j 1 --verify --target=aarch64-windows --no-cc -o "$out/create-dir-all.exe"
# A standalone main, kept separate from the object interop harness.
"$cc" library/std/tests/test_file_modes.cf -I library -j 1 --verify \
    --target=x86_64-freebsd --emit-obj -o "$out/file-modes.o"
"$cc" library/std/tests/test_remove_file.cf -I library -j 1 --verify \
    --target=x86_64-freebsd --emit-obj -o "$out/remove-file.o"
"$cc" library/std/tests/test_create_dir.cf -I library -j 1 --verify \
    --target=x86_64-freebsd --emit-obj -o "$out/create-dir.o"
"$cc" library/std/tests/test_file_modes.cf -I library -j 1 --verify \
    --target=aarch64-windows --no-cc -o "$out/file-modes.exe"
"$cc" library/std/tests/test_remove_file.cf -I library -j 1 --verify \
    --target=aarch64-windows --no-cc -o "$out/remove-file.exe"
"$cc" library/std/tests/test_create_dir.cf -I library -j 1 --verify \
    --target=aarch64-windows --no-cc -o "$out/create-dir.exe"
"$cc" coffee/platform/windows/tests/hello.cf --target=aarch64-windows --no-cc -o "$out/hello.exe"
export PATH="$(dirname "$cc"):$PATH"
coffee/platform/windows/arm64/build.sh "$out/windows"
coffee/platform/macos/build.sh "$out/mac"
COFFEE2="$cc" coffee/platform/macos/tea/build.sh "$out/tea"
coffee/jit/portable/build.sh "$cc" "$out"
