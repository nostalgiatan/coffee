#requires -Version 7.0
# Cross-build on Linux, or prove a fixed point on a native Windows host.
param(
    [Parameter(Mandatory)][string] $Compiler,
    [Parameter(Mandatory)][string] $Output,
    [Parameter(Mandatory)][ValidateSet('x86_64','aarch64')][string] $Cpu,
    [switch] $VerifyBootstrap
)
$ErrorActionPreference = 'Stop'
$tool = (Resolve-Path -LiteralPath $Compiler).Path
$repo = (Resolve-Path -LiteralPath "$PSScriptRoot/../../../..").Path
$out = [IO.Path]::GetFullPath($Output)
$work = Join-Path $out ([IO.Path]::GetRandomFileName())
$ir = Join-Path $work 'ir'
$null = New-Item -ItemType Directory -Path $ir
$windows = "$repo/coffee/platform/windows"
$target = "$Cpu-windows"
if ($VerifyBootstrap) {
    $hostCpu = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    if (!$IsWindows -or !(($Cpu -eq 'aarch64' -and $hostCpu -eq 'Arm64') -or
        ($Cpu -eq 'x86_64' -and $hostCpu -eq 'X64'))) {
        throw 'Bootstrap verification requires a matching native Windows host'
    }
}
# Source-local imports win over -I. Stage only the files needing host adapters.
foreach ($unit in 'main','incr','incr_own','module_loans','scalar','wasm','wasm_module') {
    Copy-Item -LiteralPath "$repo/coffee/driver/src/$unit.cf" -Destination $work
}
Copy-Item -LiteralPath "$PSScriptRoot/driver_host.cf" -Destination $work
Copy-Item "$repo/coffee/ir/src/*.cf" -Destination $ir
Copy-Item -LiteralPath "$PSScriptRoot/host_io.cf" -Destination $ir
$includes = @('-I',$ir,'-I',$PSScriptRoot,'-I',$windows,'-I',"$repo/library",
    '-I',"$repo/library/std/src/platform/windows")
foreach ($part in 'driver','ld','own','types','sema','parser','lexer') {
    $includes += @('-I',"$repo/coffee/$part/src")
}
$flags = @('-j','1','--verify',"--target=$target",'--emit-obj')
$previous = (Get-FileHash -LiteralPath $tool).Hash
$saved = $env:PATH
try {
    $env:PATH = ''
    $passes = if ($VerifyBootstrap) { 2 } else { 1 }
    for ($pass = 1; $pass -le $passes; $pass++) {
        $image = if ($pass -eq $passes) { "$out/coffee2.exe" } else { "$work/gen1.exe" }
        & $tool "$work/main.cf" @includes @flags -o "$work/main.obj"
        if ($LASTEXITCODE) { throw "Driver compilation failed on pass $pass" }
        & $tool "$PSScriptRoot/files_io.cf" @includes @flags -o "$work/files.obj"
        if ($LASTEXITCODE) { throw "File adapter compilation failed on pass $pass" }
        & $tool "--target=$target" --link-objects "$work/main.obj" "$work/files.obj" --no-cc --import-lib=kernel32 --import-lib=shell32 -o $image
        if ($LASTEXITCODE) { throw "Built-in PE link failed on pass $pass" }
        $digest = (Get-FileHash -LiteralPath $image).Hash
        Write-Host "$target pass $pass SHA256 $digest"
        if ($VerifyBootstrap -and $digest -ne $previous) { throw 'Windows compiler differs from its bootstrap image' }
        $tool = $image
    }
} finally {
    $env:PATH = $saved
}
