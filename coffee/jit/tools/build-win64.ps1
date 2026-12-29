# Build the JIT DLL and worker in an x64 MSVC Developer PowerShell.
param(
    [Parameter(Mandatory)][string] $Compiler,
    [Parameter(Mandatory)][string] $Output,
    [switch] $WithHost
)
$ErrorActionPreference = 'Stop'
$cc = (Resolve-Path -LiteralPath $Compiler).Path
$jit = (Resolve-Path "$PSScriptRoot/..").Path
$src = Split-Path $jit
$platform = "$src/platform/windows"
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Use an x64 MSVC developer shell' }
$out = (New-Item -ItemType Directory -Path $Output).FullName
$stage = (New-Item -ItemType Directory -Path "$out/stage").FullName

# Match build-win64.sh. Coffee resolves imports beside the importer first.
foreach ($unit in 'embed_core', 'embed_owner', 'embed_config', 'loader', 'batch', 'lazy') {
    Copy-Item -LiteralPath "$jit/src/$unit.cf" -Destination $stage
}
foreach ($file in 'library.cf', 'windows_entry.cf', 'embed_gate.cf', 'batch_gate.cf', 'jit_win.cfc') {
    Copy-Item -LiteralPath "$jit/windows/$file" -Destination $stage
}
Copy-Item -LiteralPath "$platform/image_host.cf", "$platform/kernel32.cfc" -Destination $stage
Copy-Item -LiteralPath "$jit/native/lazy_gate.cf", "$jit/native/lazy_dispatch.cfc" -Destination $stage
$inc = @('-I', $stage, '-I', $platform)
foreach ($part in 'jit', 'ld', 'driver', 'ir', 'own', 'types', 'sema', 'parser', 'lexer') {
    $inc += @('-I', "$src/$part/src")
}
$flags = @('--target=x86_64-windows', '-j', '1', '--verify', '--emit-obj')
$cflags = @('/nologo', '/std:c11', '/O2', '/MD', '/D_CRT_SECURE_NO_WARNINGS')
$saved = $env:CFJIT_LIB_DIR_X86_64_PC_WINDOWS_MSVC
Push-Location $out
try {
    # Keep related functions on nearby pages when LINK sorts COFF suffixes.
    & $cc "$stage/library.cf" @inc @flags --coff-order=source -o core.obj
    if ($LASTEXITCODE) { throw 'DLL object compilation failed' }
    $native = foreach ($unit in 'gates', 'worker_client', 'jobs_win', 'snapshot') {
        "$jit/windows/$unit.c"
    }
    cl.exe @cflags /LD @native core.obj /link "/def:$jit/windows/cfjit.def" /out:cfjit.dll /implib:cfjit.lib /Brepro
    if ($LASTEXITCODE) { throw 'DLL link failed' }
    Copy-Item -LiteralPath "$jit/include/cfjit.h" -Destination $out

    & $cc "$jit/windows/main.cf" @inc @flags -o main.obj
    if ($LASTEXITCODE) { throw 'Worker object compilation failed' }
    # Bind the UTF-8 adapters directly in place of GNU ld --wrap.
    $aliases = foreach ($op in 'open', 'read', 'write', 'access', 'getcwd', 'remove') {
        "/D__wrap_$op=$op"
    }
    cl.exe @cflags /D_CRT_DECLARE_NONSTDC_NAMES=0 @aliases main.obj "$platform/host.c" "$jit/windows/process.c" shell32.lib /link /stack:33554432 /out:cfjit.exe /Brepro
    if ($LASTEXITCODE) { throw 'Worker link failed' }
    if ($WithHost) {
        $env:CFJIT_LIB_DIR_X86_64_PC_WINDOWS_MSVC = $out
        cargo build --offline --locked --release --target x86_64-pc-windows-msvc --manifest-path "$jit/bindings/rust/Cargo.toml" --bin cfjit-host --target-dir "$out/target"
        if ($LASTEXITCODE) { throw 'Rust host build failed' }
        Copy-Item -LiteralPath "$out/target/x86_64-pc-windows-msvc/release/cfjit-host.exe" -Destination $out
    }
} finally {
    $env:CFJIT_LIB_DIR_X86_64_PC_WINDOWS_MSVC = $saved
    Pop-Location
}
