# windows-11-arm, PowerShell 7, matching checkout and build.sh artifacts.
# pwsh -File coffee/platform/windows/arm64/native.ps1 -Objects arm-objects
# Add -BuiltinPE once the compiler includes the ARM64 PE linker.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Objects,
    [switch] $BuiltinPE
)
$ErrorActionPreference = 'Stop'
if ([Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'Arm64') {
    throw 'Native smoke requires Windows on ARM64'
}
$out = (Resolve-Path -LiteralPath $Objects).Path
$platform = (Resolve-Path "$PSScriptRoot/..").Path
if ($env:VSCMD_ARG_TGT_ARCH -ne 'arm64') {
    $finder = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.ARM64 -property installationPath
    if (!$vs) { throw 'Missing MSVC ARM64 tools' }
    $dev = "$vs\Common7\Tools\VsDevCmd.bat"
    $vars = & cmd.exe /d /c "call `"$dev`" -no_logo -arch=arm64 -host_arch=x64 && set"
    if ($LASTEXITCODE) { throw 'VsDevCmd failed' }
    foreach ($line in $vars) {
        if ($line -match '^([^=]+)=(.*)$') {
            [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
        }
    }
}

function Assert-Arm64([string] $Path) {
    $data = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Path).Path)
    $offset = 0
    if ($Path.EndsWith('.exe')) {
        $pe = [BitConverter]::ToInt32($data, 60)
        if ([BitConverter]::ToUInt32($data, $pe) -ne 0x4550) { throw "Invalid PE $Path" }
        $offset = $pe + 4
    }
    if ([BitConverter]::ToUInt16($data, $offset) -ne 0xaa64) { throw "Expected ARM64 in $Path" }
}

function Test-Lsp {
    $start = [Diagnostics.ProcessStartInfo]::new("$out\cflsp.exe")
    $start.UseShellExecute = $false
    $start.RedirectStandardInput = $true
    $start.RedirectStandardOutput = $true
    $start.StandardInputEncoding = [Text.UTF8Encoding]::new($false)
    $proc = [Diagnostics.Process]::Start($start)
    try {
        $reply = $proc.StandardOutput.ReadToEndAsync()
        foreach ($body in @(
            '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}',
            '{"jsonrpc":"2.0","id":2,"method":"shutdown"}',
            '{"jsonrpc":"2.0","method":"exit"}'
        )) {
            $proc.StandardInput.Write("Content-Length: $($body.Length)`r`n`r`n$body")
        }
        $proc.StandardInput.Close()
        if (!$proc.WaitForExit(30000)) { $proc.Kill(); throw 'LSP timed out' }
        $frames = $reply.GetAwaiter().GetResult() -csplit 'Content-Length: '
        if ($proc.ExitCode -or $frames.Count -ne 3 -or $frames[0]) { throw "Bad LSP output $frames" }
        foreach ($i in 1,2) {
            $length, $json = $frames[$i] -split "`r`n`r`n", 2
            $msg = ConvertFrom-Json $json
            if ([int]$length -ne $json.Length -or $msg.id -ne $i -or
                $msg.PSObject.Properties.Name -notcontains 'result' -or
                ($i -eq 1 -and $msg.result.serverInfo.name -ne 'cflsp') -or
                ($i -eq 2 -and $null -ne $msg.result)) { throw "Bad LSP frame $json" }
        }
    } finally { $proc.Dispose() }
}

Push-Location $out
try {
    $compile = @('/nologo','/std:c11','/MT','/utf-8','/D_CRT_SECURE_NO_WARNINGS','/c')
    # Fully commit the stack because generated ARM64 frames can span guard pages.
    $link = @('/nologo','/machine:arm64','/subsystem:console','/stack:33554432,33554432','kernel32.lib')
    & cl.exe @compile "$PSScriptRoot/bridge.c" /Fobridge.obj
    if ($LASTEXITCODE) { throw 'Bridge compilation failed' }
    foreach ($tool in 'coffee2','tea','cflsp') {
        Assert-Arm64 "$tool.obj"
        $source = "$platform/host.c"
        $flags = @()
        if ($tool -eq 'tea') { $source = "$platform/../../tea/windows/tea.c" }
        if ($tool -eq 'cflsp') { $flags += '/D__wrap_write=cf_lsp_write' }
        & cl.exe @compile @flags $source "/Fo$tool-host.obj"
        if ($LASTEXITCODE) { throw "$tool host compilation failed" }
        & link.exe @link "$tool.obj" "$tool-host.obj" bridge.obj shell32.lib crypt32.lib oldnames.lib "/out:$tool.exe"
        if ($LASTEXITCODE) { throw "$tool link failed" }
        Assert-Arm64 "$tool.exe"
    }

    $smoke = New-Item -ItemType Directory -Path "smoke $([guid]::NewGuid())"
    Push-Location $smoke.FullName
    try {
        & "$out/tea.exe" init demo
        if ($LASTEXITCODE) { throw 'tea init failed' }
        & "$out/tea.exe" lock
        if ($LASTEXITCODE) { throw 'tea lock failed' }
        & "$out/tea.exe" check --locked -j 1
        if ($LASTEXITCODE) { throw 'tea check failed' }
        & "$out/coffee2.exe" src/main.cf -j 1 --verify --emit-obj -o hello.obj
        if ($LASTEXITCODE) { throw 'Native compilation failed' }
        Assert-Arm64 hello.obj
        & link.exe @link hello.obj libcmt.lib libvcruntime.lib libucrt.lib /out:hello.exe
        if ($LASTEXITCODE) { throw 'Sample link failed' }
        Assert-Arm64 hello.exe
        $greeting = & .\hello.exe
        if ($LASTEXITCODE -or "$greeting" -cne 'Hello, Coffee!') { throw 'Sample failed' }
        Test-Lsp
        if ($BuiltinPE) {
            $json = & "$out/tea.exe" test --locked --json -j 1 tests/test_main.cf
            if ($LASTEXITCODE -or "$json" -cne '{"file":"tests/test_main.cf","status":"success","exit_code":0,"cached":false,"output":""}') {
                throw "Unexpected Tea JSON report: $json"
            }
            & "$out/tea.exe" build --target=aarch64-windows --locked -j 1
            if ($LASTEXITCODE) { throw 'tea build failed' }
            Assert-Arm64 target/build/demo.exe
            $greeting = & .\target\build\demo.exe
            if ($LASTEXITCODE -or "$greeting" -cne 'Hello, Coffee!') { throw 'Built-in PE sample failed' }
            Add-Content coffee.toml "`n[features]`nfast = []"
            @'
def main() -> int:
    when target.arch == "aarch64" and build.feature("fast"):
        return 42
    else:
        return 1
'@ | Set-Content src/main.cf -Encoding utf8NoBOM
            & "$out/tea.exe" run --features fast -j 1
            if ($LASTEXITCODE -ne 42) { throw 'ARM64 feature selection or output replacement failed' }
        }
    } finally { Pop-Location }
    Write-Host 'ARM64 coffee2, tea and cflsp smoke passed'
} finally { Pop-Location }
