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
function Get-VerifiedArtifact([string]$Name) {
    $file = "$drivers/$Name"
    $hash = (Get-FileHash -LiteralPath $file).Hash
    if ($manifest -notcontains "$hash  $Name") { throw "Invalid digest for $Name" }
    return $file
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
    $compiler = Get-VerifiedArtifact "$side.exe"
    $out = "$Root/$side"
    & "$src/coffee/jit/tools/build-win64.ps1" -Compiler $compiler -Output $out
    Push-Location $out
    try {
        Invoke-CheckedProgram $compiler "$kernels/work.cf" -O3 --verify -j 1 --emit-obj -o work.obj
        Invoke-CheckedProgram $compiler "$kernels/work.cf" -O3 --verify -j 1 --emit-lib=runtime -o work.cflib
        Invoke-CheckedProgram $compiler "$kernels/../cold.cf" -O1 --verify -j 1 --emit-lib -o profile-portable.cflib
        Invoke-CheckedProgram $compiler "$kernels/../cold.cf" -O1 --verify -j 1 --emit-lib=runtime -o profile-runtime.cflib
        Invoke-CheckedProgram $compiler "$kernels/../cold.cf" -O1 --verify -j 1 --emit-obj -o cold.obj
        Invoke-CheckedProgram $clang -std=c11 -O3 -Wall -Wextra -Werror -c "$kernels/../cold.c" -o cold-clang.obj
        Invoke-CheckedProgram link.exe /nologo /dll /noentry /out:cold-clang.dll /export:line_total cold-clang.obj
        Invoke-CheckedProgram link.exe /nologo /dll /noentry /out:cold.dll /export:line_total cold.obj
        Invoke-CheckedProgram cl.exe /nologo /std:c11 /O2 /MT /D_CRT_SECURE_NO_WARNINGS "$PSScriptRoot/first.c" /Fe:first.exe
        # Keep Clang and Coffee AOT in separate translation units. The
        # reload probe also needs independent DLLs exporting the mix entry.
        if ($side -eq 'candidate') {
            foreach ($image in 'work.cflib','profile-portable.cflib','profile-runtime.cflib') {
                Invoke-CheckedProgram $compiler --check-lib $image --target=x86_64-windows
            }
        }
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
        # shell32.lib lives on the Windows SDK linker search path.
        Invoke-CheckedProgram $clang -std=c11 -O2 -D_CRT_SECURE_NO_WARNINGS -I . "$tests/host.c" -Xlinker shell32.lib -o host.exe
        Invoke-CheckedProgram .\host.exe "$out/cfjit.dll" "$out/first.cflib" "$out/second.cflib" "$out/cfjit.exe" "$out/worker_plugin.cflib"
        if ($side -eq 'candidate') {
            $first = Get-VerifiedArtifact 'first.runtime.x86_64-windows.cflib'
            $second = Get-VerifiedArtifact 'second.runtime.x86_64-windows.cflib'
            $plugin = Get-VerifiedArtifact 'worker_plugin.runtime.x86_64-windows.cflib'
            Invoke-CheckedProgram .\host.exe "$out/cfjit.dll" $first $second "$out/cfjit.exe" $plugin
        }
        Invoke-CheckedProgram $compiler "$PSScriptRoot/../contention.cf" -j 1 -O1 --verify --emit-lib=runtime -o contention.cflib
        Invoke-CheckedProgram $compiler "$PSScriptRoot/../scope_abi.cf" -j 1 -O1 --verify --emit-lib=runtime -o scope_abi.cflib
        $client = 'http_pool_client'
        Copy-Item -LiteralPath "$PSScriptRoot/../../../../../library/std/tools/$client.cf" -Destination "$src/pool-probe.cf"
        Push-Location $src
        try {
            Invoke-CheckedProgram $compiler pool-probe.cf -I library -j 1 --verify --no-cc -o "$out/pool-client.exe"
        } finally {
            Pop-Location
        }
        $scopeFlags = @()
        $scopeFlags += '/DCFJIT_PERF_DIRECT'
        Invoke-CheckedProgram cl.exe /nologo /std:c11 /O2 /MT /D_CRT_SECURE_NO_WARNINGS @scopeFlags "$PSScriptRoot/../scope.c" cfjit.lib /Fe:scope.exe
        if ($side -eq 'candidate') {
            Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../../hybrid/check.py" $compiler "$out/cfjit.dll"
            Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../../../tests/check_source.py" "$out/cfjit.dll"
            Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../managed.py" $compiler "$out/cfjit.dll"
        }
        Get-FileHash -LiteralPath $compiler, 'cfjit.dll', 'cfjit.exe', 'work.obj', 'work.cflib', 'profile-portable.cflib', 'profile-runtime.cflib', 'reference.dll', 'aot.dll', 'kernels.exe', 'lifecycle.exe', 'cold-clang.dll', 'cold.dll', 'first.exe', 'scope.exe', 'contention.cflib' |
            ForEach-Object { "$($_.Hash)  $(Split-Path -Leaf $_.Path)" } |
            Set-Content "$reports/$side.sha256"
    } finally {
        Pop-Location
    }
}
if ((Get-FileHash -LiteralPath "$Root/previous/contention.cflib").Hash -ne
    (Get-FileHash -LiteralPath "$Root/candidate/contention.cflib").Hash) {
    throw 'Scope test inputs differ'
}
$order = if ($Round -eq 2) { 'candidate','previous' } else { 'previous','candidate' }
$order | Set-Content "$reports/demand-order.txt" -Encoding ascii
foreach ($side in $order) {
    $compiler = Get-VerifiedArtifact "$side.exe"
    $out = "$Root/$side"
    Push-Location $out
    try {
        Invoke-CheckedProgram .\scope.exe contention.cflib "$reports/$side-groups.csv" | Set-Content "$reports/$side-scope.csv" -Encoding ascii
        $sparseArgs = @()
        if ($side -ne 'candidate') { $sparseArgs += '--baseline' }
        Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../sparse.py" $compiler "$out/cfjit.dll" "$reports/$side-sparse.csv" @sparseArgs
        Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../demand.py" $compiler "$out/cfjit.dll" "$reports/$side-demand.json"
    } finally {
        Pop-Location
    }
}
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/measure.py" $Root $Round
$compiler = Get-VerifiedArtifact 'candidate.exe'
Push-Location $Root
try {
    Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../callable.py" "$reports/callable.csv" $Round
    Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../churn.py" "$reports/churn.csv" $Round --compiler $compiler
} finally {
    Pop-Location
}
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../../../../../library/std/tools/http_pool_peer.py" "$Root/candidate/pool-client.exe" --baseline "$Root/previous/pool-client.exe" --round $Round --output "$reports/http-pool.csv"
$web = (Resolve-Path "$PSScriptRoot/../../../../../library/std").Path
Invoke-CheckedProgram $compiler "$web/tools/web_probe.cf" -I "$web/.." -I "$web/src/platform/windows" -j 1 --verify --no-cc -o "$Root/candidate/web.exe"
Invoke-CheckedProgram python.exe -B "$web/tools/web_peer.py" "$Root/candidate/web.exe" "$reports/web.csv" $Round
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../../../../tea/tools/check_libtea.py" $compiler --matrix

Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../../build-serial.py" --compiler $compiler --output "$Root/serial-source" --source --smoke
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../../build-serial.py" --compiler $compiler --output "$Root/source-trace" --source --trace --smoke
Invoke-CheckedProgram "$Root/candidate/reclaim.exe" "$Root/source-trace/cfjit-serial.dll" | Tee-Object "$reports/source-trace.heap"
Invoke-CheckedProgram "$Root/candidate/reclaim.exe" "$Root/serial-source/cfjit-serial.dll" | Tee-Object "$reports/source.heap"

# Keep all linker experiments outside the existing full-runtime timings.
$gcc = (Get-Command gcc.exe -CommandType Application -ErrorAction SilentlyContinue |
    Select-Object -First 1).Source
if (!$gcc) {
    $gcc = @('C:\mingw64\bin\gcc.exe','C:\msys64\mingw64\bin\gcc.exe','C:\msys64\ucrt64\bin\gcc.exe') |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
if (!$gcc -or (& $gcc -dumpmachine) -ne 'x86_64-w64-mingw32') { throw 'MinGW-w64 x64 GCC required' }
Invoke-CheckedProgram $gcc --version | Set-Content "$reports/mingw.txt"
Push-Location $Root
try {
    Invoke-CheckedProgram cl.exe /nologo /std:c11 /O2 /MT /D_CRT_SECURE_NO_WARNINGS "$PSScriptRoot/linkers.c" /Fe:linkers.exe
    Invoke-CheckedProgram python.exe -B "$PSScriptRoot/linkers.py" $Root $Round $gcc
    Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../interleaved.py" $reports $Round --image "$Root/linkers-512/image.cflib"
} finally {
    Pop-Location
}
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../phase_report.py" "$Root/phase-report.exe" --compiler $compiler --reports $reports
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/trace_serial.py" $Root $Round $gcc
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../source_owners.py" "$Root/candidate/cfjit.dll" "$reports/source-owners.json" --reader "$Root/phase-report.exe"
# Run one coordinator against a separate threaded, indexed-load diagnostic DLL.
& "$PSScriptRoot/../../build-win64.ps1" -Compiler $compiler -Output "$Root/load-trace" -TraceLoad
Invoke-CheckedProgram python.exe -B "$PSScriptRoot/../load_trace.py" $compiler "$Root/load-trace/cfjit.dll" "$reports/indexed-load.cftrace" --reader "$Root/phase-report.exe"
# Run after timed work, using the same verified candidate as the reader.
$coffee = (Resolve-Path "$PSScriptRoot/../../../..").Path
Invoke-CheckedProgram python.exe -B "$coffee/driver/tests/test_module_receipts.py" $compiler
Invoke-CheckedProgram $compiler "$coffee/prof/tests/test_trace.cf" -I "$coffee/prof/src" -I "$coffee/ir/src" --verify -j 1 -o "$Root/test-trace.exe"
Invoke-CheckedProgram "$Root/test-trace.exe"
