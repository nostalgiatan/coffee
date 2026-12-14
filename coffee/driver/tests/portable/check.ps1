$ErrorActionPreference = 'Stop'
if ([Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'Arm64') {
    throw 'Expected native Windows ARM64'
}
& .\check.exe
if ($LASTEXITCODE -ne 42) { throw "ARM64 DLL returned $LASTEXITCODE" }
Write-Host 'Native Windows ARM64 Coffee DLL passed'
exit 0
