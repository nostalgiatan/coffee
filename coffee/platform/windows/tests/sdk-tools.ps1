# Standalone tests for the native PE linker and process profiler.
param([Parameter(Mandatory)][string] $Kit)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = (Resolve-Path -LiteralPath $Kit).Path
$dir = New-Item -ItemType Directory -Path "$root/工具 $([IO.Path]::GetRandomFileName())"
$savedPath = $env:PATH
Push-Location -LiteralPath $dir.FullName
try {
    $env:PATH = ''
    Set-Content -LiteralPath '示例 程序.cf' -Encoding utf8NoBOM -Value @'
from std.args import read_args
def main() -> int:
    try:
        let a = read_args()?
        if a.len == 4 and a.items[1] == "测试 路径" and a.items[2] == "" and a.items[3] == "end\\":
            return 42
    except Error as err:
        return 2
    return 1
'@
    & "$root/coffee2.exe" '示例 程序.cf' -I "$root/library" --emit-obj --verify -j 1 -o '程序.obj'
    if ($LASTEXITCODE) { throw 'Could not compile the link probe' }
    foreach ($bad in '--import-lib=unknown','--target=aarch64-windows','--import-lib=kernel32') {
        & "$root/cfld.exe" '程序.obj' $bad -o bad.exe
        if (!$LASTEXITCODE -or (Test-Path bad.exe)) { throw "Unexpected link success with $bad" }
    }
    $imports = @('--import-lib=kernel32','--import-lib=shell32')
    & "$root/cfld.exe" '程序.obj' @imports -o '测试 程序.exe'
    if ($LASTEXITCODE) { throw 'Standalone PE link failed' }
    & "$root/coffee2.exe" --link-objects '程序.obj' @imports --no-cc -o driver.exe
    if ($LASTEXITCODE -or (Get-FileHash '测试 程序.exe').Hash -ne (Get-FileHash driver.exe).Hash) {
        throw 'Standalone and driver PE links disagree'
    }
    & "$root/cfprof.exe" -- '.\missing.exe'
    if ($LASTEXITCODE -ne 127) { throw 'Unexpected missing-child status' }
    $report = & "$root/cfprof.exe" -- '.\测试 程序.exe' '测试 路径' '' 'end\'
    if ($LASTEXITCODE -ne 42 -or "$report" -cnotmatch '^cfprof: wall_us=\d+ user_us=\d+ kernel_us=\d+ peak_working_set_bytes=[1-9]\d* exit=42$') {
        throw "Unexpected profile: $report (status $LASTEXITCODE)"
    }
    & "$root/cfld.exe" --version
    if ($LASTEXITCODE) { throw 'Linker version failed' }
    Write-Host "PASS cfld and cfprof with empty PATH. $report"
} finally {
    $env:PATH = $savedPath
    Pop-Location
}
