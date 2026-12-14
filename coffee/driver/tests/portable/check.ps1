$ErrorActionPreference = 'Stop'
if ([Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'Arm64') {
    throw 'Expected native Windows ARM64'
}
$p = Start-Process -FilePath (Resolve-Path .\check.exe) -Wait -PassThru
if ($p.ExitCode -ne 42) { throw "ARM64 DLL returned $($p.ExitCode)" }
Write-Host 'Native Windows ARM64 Coffee DLL passed'
