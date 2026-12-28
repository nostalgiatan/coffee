#requires -Version 7.0
# Run with a native PowerShell and a compiler built for the same Windows CPU.
param(
    [Parameter(Mandatory)][string] $Compiler,
    [Parameter(Mandatory)][string] $Work
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$driver = (Resolve-Path -LiteralPath $Compiler).Path
switch ([Runtime.InteropServices.RuntimeInformation]::OSArchitecture) {
    'Arm64' { $machine = 0xaa64; $target = 'aarch64-windows' }
    'X64'   { $machine = 0x8664; $target = 'x86_64-windows' }
    default { throw 'Expected x64 or ARM64 Windows' }
}

function Assert-NativeImage([string] $Path) {
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Path).Path)
    $pe = [BitConverter]::ToInt32($bytes, 60)
    if ([BitConverter]::ToUInt16($bytes, 0) -ne 0x5a4d -or
        [BitConverter]::ToUInt32($bytes, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($bytes, $pe + 4) -ne $machine) {
        throw "Expected $target PE in $Path"
    }
}

function Invoke-Driver([string[]] $Options, [string] $Pattern = '', [int] $Status = 0) {
    $output = & $driver @Options 2>&1
    if ($LASTEXITCODE -ne $Status -or ($output -join "`n") -cnotmatch $Pattern) {
        throw "coffee2 $Options returned $LASTEXITCODE, expected $Status /$Pattern/`n$output"
    }
}

function Assert-Program([string] $Path) {
    Assert-NativeImage $Path
    & $Path
    if ($LASTEXITCODE -ne 42) { throw "$Path returned $LASTEXITCODE, expected 42" }
}

Assert-NativeImage $driver
$dir = New-Item -ItemType Directory -Path (Join-Path $Work "测试 $([IO.Path]::GetRandomFileName())")
$savedPath = $env:PATH
Push-Location -LiteralPath $dir.FullName
try {
    # The compiler must not need an external compiler or linker on PATH.
    $env:PATH = $dir.FullName
    $library = '计算 例子.cf'
    Set-Content -LiteralPath $library -Encoding utf8NoBOM -Value 'c def twice(x: int) -> int: return x * 2'
    Invoke-Driver @($library, '--emit-lib=runtime', '--features=fast', '--verify', '-j', '1')
    $image = "计算 例子.runtime.$target.cflib"
    Invoke-Driver @('--inspect-lib', $image, '--entry=twice', '--signature=(i64)->i64') "target=$target`: decode OK"
    Invoke-Driver @('--check-lib', $image, "--target=$target", '--features=fast') 'features=\[fast\]'
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $image).Path)
    $bytes[-1] = $bytes[-1] -bxor 1
    [IO.File]::WriteAllBytes((Join-Path $dir.FullName '损坏 库.cflib'), $bytes)
    Invoke-Driver @('--inspect-lib', '损坏 库.cflib') 'checksum mismatch' 1

    # PE exports carry an ASCII DLL basename even in a Unicode directory.
    Invoke-Driver @($library, '--shared', '--verify', '-j', '1', '-o', 'twice.dll')
    $dll = (Resolve-Path -LiteralPath 'twice.dll').Path
    Assert-NativeImage $dll
    $handle = [Runtime.InteropServices.NativeLibrary]::Load($dll)
    try {
        $null = [Runtime.InteropServices.NativeLibrary]::GetExport($handle, 'twice')
    } finally {
        [Runtime.InteropServices.NativeLibrary]::Free($handle)
    }

    $null = New-Item -ItemType Directory -Path '源码 目录'
    Set-Content '源码 目录/score.cf' -Encoding utf8NoBOM -Value 'def score() -> int: return 42'
    Set-Content '源码 目录/main.cf' -Encoding utf8NoBOM -Value @(
        'from score import score', 'def main() -> int: return score()'
    )
    $build = @('源码 目录/main.cf', '-j', '1', '--verify')
    Invoke-Driver $build
    Assert-Program '.\a.exe'
    Invoke-Driver ($build + @('--emit-obj', '-o', '程序.obj'))
    $objects = @('--link-objects','程序.obj','--no-cc','-o','relinked.exe')
    Invoke-Driver ($objects + @('--import-lib=bogus')) 'supported Windows library' 2
    Invoke-Driver ($objects + @('--import-lib=kernel32','--import-lib=kernel32')) 'once per library' 2
    if (Test-Path -LiteralPath 'relinked.exe') { throw 'Rejected import produced a PE image' }
    Invoke-Driver ($objects + @('--import-lib=kernel32'))
    Assert-Program '.\relinked.exe'
    $modules = $build + @('--no-cc', '--modules', '模块 cache', '--time', '-o', '模块 程序.exe')
    Invoke-Driver $modules
    Invoke-Driver $modules '\(manifest hit\)'
    Assert-Program '.\模块 程序.exe'
    Rename-Item -LiteralPath '源码 目录' -NewName 'offline'
    $link = @('--link-modules', '模块 cache', '--incremental', '链接 cache', '--no-cc', '--verify',
              '-j', '1', '--time', '-o', '重建 程序.exe')
    Invoke-Driver $link '\(native link\)'
    Invoke-Driver $link '\(image hit\)'
    Rename-Item -LiteralPath '重建 程序.exe' -NewName 'saved.exe'
    Invoke-Driver $link '\(image restored\)'
    if ((Get-FileHash '模块 程序.exe').Hash -ne (Get-FileHash '重建 程序.exe').Hash) {
        throw 'Restored executable differs from the original modular build'
    }
    Assert-Program '.\重建 程序.exe'
    # Leave the invoking CI shell with a successful native exit status.
    Invoke-Driver @('--version') '^coffee2 '
    Write-Host "PASS $target built-in driver, CFL2, DLL and module cache"
} finally {
    $env:PATH = $savedPath
    Pop-Location
}
