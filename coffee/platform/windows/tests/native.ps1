# Run on an extracted, disposable SDK in a writable directory.
param(
    [Parameter(Mandatory)][string] $Kit,
    [ValidateRange(1,128)][int] $Waves = 16
)
$ErrorActionPreference = 'Stop'
$kitPath = (Resolve-Path $Kit).Path
$client = (Resolve-Path "$PSScriptRoot/../../../../apps/cfserver/tools/stress.cf").Path
$net = (Resolve-Path "$PSScriptRoot/../../../../library/std/tests/test_net_async.cf").Path
$tea = Join-Path $kitPath 'tea.exe'
function Invoke-TeaCheck {
    param([int] $Expected, [string[]] $Arguments)
    & $tea @Arguments
    if ($LASTEXITCODE -ne $Expected) {
        throw "tea $Arguments returned $LASTEXITCODE, expected $Expected"
    }
}

Push-Location $kitPath
try {
    .\smoke.cmd
    if ($LASTEXITCODE) { throw 'SDK smoke failed' }
    $readme = Get-Content -Raw -LiteralPath "$PSScriptRoot/../../../../README.md"
    function Get-ExampleBlock([string] $Kind) {
        $fence = '```'
        $pattern = "(?ms)^$fence$Kind\r?\n(.+?)^$fence\r?$"
        $part = [regex]::Match($readme, $pattern)
        if (!$part.Success) { throw "Missing README block for $Kind" }
        return $part.Groups[1].Value
    }
    Set-Content -Path job.cf -Encoding utf8NoBOM -NoNewline -Value (Get-ExampleBlock coffee)
    .\coffee2.exe job.cf -I library/std/src --no-cc -o job.exe
    if ($LASTEXITCODE) { throw 'README compilation failed' }
    $output = .\job.exe
    if ($LASTEXITCODE -or ($output -join "`n") -cne (Get-ExampleBlock text).TrimEnd().Replace("`r","")) {
        throw 'Unexpected README output'
    }
    Write-Host 'README output verified'
    .\coffee2.exe $net -I library -j 1 --verify --no-cc -o net-test.exe
    if ($LASTEXITCODE) { throw 'Network test compilation failed' }
    .\net-test.exe
    if ($LASTEXITCODE) { throw "Socket checks failed with $LASTEXITCODE" }

    $project = New-Item -ItemType Directory -Path 'offline test'
    Push-Location $project.FullName
    try {
        Invoke-TeaCheck 0 @('init', 'demo')
        Invoke-TeaCheck 0 @('lock')
        Invoke-TeaCheck 0 @('test', '--locked', '-j', '1')
        Invoke-TeaCheck 0 @('pack', '--deps', '--to', 'app.pack')
        Invoke-TeaCheck 0 @('unpack', 'app.pack', '--to', 'restored')
        $outside = New-Item -ItemType Directory -Path 'outside'
        $link = New-Item -ItemType Junction -Path 'junction' -Target $outside.FullName
        if ($link.LinkType -ne 'Junction') { throw 'Expected a directory junction' }
        Invoke-TeaCheck 1 @('pack', '--to', 'junction/bad.pack')
        Invoke-TeaCheck 1 @('unpack', 'app.pack', '--to', 'junction/bad')
        if (Get-ChildItem -Force $outside.FullName) { throw 'Unexpected junction write' }
        Set-Location restored
        Invoke-TeaCheck 0 @('lock')
        Invoke-TeaCheck 0 @('build', '--locked')
        Invoke-TeaCheck 0 @('pack', '--deps', '--to', 'again.pack')
        if ((Get-FileHash .\again.pack).Hash -ne (Get-FileHash ..\app.pack).Hash) {
            throw 'Repacked archive differs'
        }
    } finally {
        Pop-Location
    }
    .\coffee2.exe $client -I library -j 1 --verify --no-cc -o stress.exe
    if ($LASTEXITCODE) { throw 'HTTP client compilation failed' }
    $info = [System.Diagnostics.ProcessStartInfo]::new("$kitPath\cfserver.exe", '--port 0')
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $server = [System.Diagnostics.Process]::Start($info)
    try {
        $line = $server.StandardOutput.ReadLineAsync()
        if (!$line.Wait(10000) -or $line.Result -notmatch '^Listening on http://127\.0\.0\.1:([1-9][0-9]{0,4})$') {
            throw 'Server did not report a loopback port'
        }
        $port = $Matches[1]
        .\stress.exe $port $Waves
        if ($LASTEXITCODE -or $server.HasExited) { throw 'HTTP stress failed' }
    } finally {
        if (!$server.HasExited) { $server.Kill() }
        $server.Dispose()
    }
} finally {
    Pop-Location
}
