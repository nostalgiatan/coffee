param(
    [Parameter(Mandatory)][string]$Root,
    [Parameter(Mandatory)][string]$Baseline,
    [Parameter(Mandatory)][ValidateSet(1,2)][int]$Round
)
$ErrorActionPreference = 'Stop'
$reports = (New-Item -ItemType Directory -Path "$Root/reports").FullName
$kernels = (Resolve-Path "$PSScriptRoot/../kernels").Path
$tests = (Resolve-Path "$PSScriptRoot/../../../tests/win64").Path
$drivers = (Resolve-Path "$Root/drivers").Path
$manifest = Get-Content -LiteralPath "$drivers/SHA256SUMS"
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    $vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
    $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'MSVC x64 tools not found' }
    Import-Module "$vs/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
}
function Invoke-CheckedProgram([string]$Executable) {
    & $Executable @args
    if ($LASTEXITCODE) { throw "$Executable $args failed with $LASTEXITCODE" }
}
# Developer PowerShell may expose both the standalone and MSVC-bundled LLVM.
$clang = (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
$clang | Set-Content "$reports/compiler-path.txt"
Invoke-CheckedProgram $clang --version | Set-Content "$reports/clang.txt"
Get-CimInstance Win32_Processor | Select-Object Name,NumberOfLogicalProcessors | ConvertTo-Json | Set-Content "$reports/cpu.json"
foreach ($side in 'previous','candidate') {
    $rev = if ($side -eq 'previous') { $Baseline } else { 'HEAD' }
    $sha = git rev-parse --verify "$rev^{commit}"
    if ($LASTEXITCODE) { throw 'Missing commit' }
    $sha | Set-Content "$reports/$side.rev"
    $src = (New-Item -ItemType Directory -Path "$Root/src-$side").FullName
    Invoke-CheckedProgram git archive "--output=$src/tree.tar" $sha coffee library
    Invoke-CheckedProgram tar -xf "$src/tree.tar" -C $src
    $compiler = "$drivers/$side.exe"
    $hash = (Get-FileHash -LiteralPath $compiler).Hash
    if ($manifest -notcontains "$hash  $side.exe") { throw "Invalid $side compiler digest" }
    $out = "$Root/$side"
    & "$src/coffee/jit/tools/build-win64.ps1" -Compiler $compiler -Output $out
    Push-Location $out
    try {
        Invoke-CheckedProgram $compiler "$kernels/work.cf" -O3 --verify -j 1 --emit-obj -o work.obj
        Invoke-CheckedProgram $compiler "$kernels/work.cf" -O3 --verify -j 1 --emit-lib=runtime -o work.cflib
        # Keep Clang and Coffee AOT in separate translation units. The
        # reload probe also needs independent DLLs exporting the mix entry.
        Invoke-CheckedProgram $clang -std=c11 -O3 -Wall -Wextra -Werror -c "$kernels/reference.c" -o reference.obj
        Invoke-CheckedProgram link.exe /nologo /dll /noentry /out:reference.dll /export:clang_mix reference.obj
        Invoke-CheckedProgram link.exe /nologo /dll /noentry /out:aot.dll /export:coffee_mix work.obj
        Invoke-CheckedProgram $clang -std=c11 -O3 -Wall -Wextra -Werror -D_CRT_SECURE_NO_WARNINGS -I . "$PSScriptRoot/kernels.c" work.obj reference.obj cfjit.lib -o kernels.exe
        Invoke-CheckedProgram cl.exe /nologo /std:c11 /O2 /MT /D_CRT_SECURE_NO_WARNINGS "$PSScriptRoot/lifecycle.c" reference.obj psapi.lib /Fe:lifecycle.exe
        Invoke-CheckedProgram cl.exe /nologo /std:c11 /O2 /MT "$tests/reclaim.c" /Fe:reclaim.exe
        Invoke-CheckedProgram .\reclaim.exe "$out/cfjit.dll" | Tee-Object "$reports/$side.heap"
        foreach ($fixture in 'first','second','worker_plugin') {
            Invoke-CheckedProgram $compiler "$tests/$fixture.cf" -I $tests -j 1 --verify --emit-lib=runtime -o "$fixture.cflib"
        }
        Invoke-CheckedProgram $clang -std=c11 -O2 -D_CRT_SECURE_NO_WARNINGS -I . "$tests/host.c" shell32.lib -o host.exe
        Invoke-CheckedProgram .\host.exe "$out/cfjit.dll" "$out/first.cflib" "$out/second.cflib" "$out/cfjit.exe" "$out/worker_plugin.cflib"
        Get-FileHash -LiteralPath $compiler, 'cfjit.dll', 'cfjit.exe', 'work.obj', 'work.cflib', 'reference.dll', 'aot.dll', 'kernels.exe', 'lifecycle.exe' |
            ForEach-Object { "$($_.Hash)  $(Split-Path -Leaf $_.Path)" } |
            Set-Content "$reports/$side.sha256"
    } finally {
        Pop-Location
    }
}
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/measure.py" $Root $Round
