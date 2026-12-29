# Run on an extracted, disposable SDK in a writable directory.
param(
    [Parameter(Mandatory)][string] $Kit,
    [ValidateRange(1,128)][int] $Waves = 16
)
$ErrorActionPreference = 'Stop'
$kitPath = (Resolve-Path $Kit).Path
$client = (Resolve-Path "$PSScriptRoot/../../../../apps/cfserver/tools/stress.cf").Path
$net = (Resolve-Path "$PSScriptRoot/../../../../library/std/tests/test_net_async.cf").Path
$reactor = Join-Path (Split-Path $net) 'test_reactor.cf'
$tea = Join-Path $kitPath 'tea.exe'
function Invoke-TeaCheck {
    param([int] $Expected, [string[]] $Arguments)
    & $tea @Arguments
    if ($LASTEXITCODE -ne $Expected) {
        throw "tea $Arguments returned $LASTEXITCODE, expected $Expected"
    }
}

$savedPath = $env:PATH
Push-Location $kitPath
try {
    # Exclude installed SDKs and C toolchains for the entire extracted-kit run.
    $env:PATH = "$kitPath;$env:SystemRoot\System32"
    $version = & .\coffee2.exe --version
    if ($LASTEXITCODE -or $version -cnotmatch '^coffee2 (\d+\.\d+\.\d+\S*)$') {
        throw "Invalid compiler version: $version"
    }
    $number = $Matches[1]
    foreach ($tool in 'cfld','cfprof','tea','cflsp','cfjit') {
        $version = & ".\$tool.exe" --version
        if ($LASTEXITCODE -or "$version" -cne "$tool $number") {
            throw "Expected $tool $number, got $version"
        }
    }
    & "$PSScriptRoot/sdk-tools.ps1" -Kit $kitPath
    # Test the compiler that actually shipped in the ZIP. A separate CI
    # bootstrap artifact could pass even if packaging selected another PE.
    & "$PSScriptRoot/../builtin/build.ps1" -Compiler "$kitPath/coffee2.exe" -Cpu x86_64 `
        -Output "$kitPath/rebuilt-driver" -VerifyBootstrap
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
    Copy-Item -LiteralPath "$PSScriptRoot/../../../jit/tests/win64/plugin.cf" -Destination 'target-check.cf'
    .\coffee2.exe target-check.cf --emit-lib=runtime -j 1 --verify
    if ($LASTEXITCODE) { throw 'Runtime library creation failed' }
    $runtime = 'target-check.runtime.x86_64-windows.cflib'
    .\coffee2.exe --check-lib $runtime
    if ($LASTEXITCODE) { throw 'Native CFL2 check failed' }
    $message = .\coffee2.exe --check-lib $runtime --target=x86_64-macos 2>&1
    if ($LASTEXITCODE -ne 1 -or ($message -join "`n") -notmatch 'target mismatch') {
        throw 'Expected a Windows to macOS target mismatch'
    }
    $portable = "$PSScriptRoot/../../../driver/tests/portable"
    .\coffee2.exe "$portable/formatter.cf" --emit-lib --verify -o formatter.cflib
    if ($LASTEXITCODE) { throw 'Portable library creation failed' }
    .\coffee2.exe "$portable/owned.cf" -I formatter.cflib --no-cc --verify -o owned.exe
    if ($LASTEXITCODE) { throw 'Portable library link failed' }
    .\owned.exe
    if ($LASTEXITCODE -ne 42) { throw "Ownership test returned $LASTEXITCODE" }
    .\coffee2.exe $net -I library -j 1 --verify --no-cc -o net-test.exe
    if ($LASTEXITCODE) { throw 'Network test compilation failed' }
    .\net-test.exe
    if ($LASTEXITCODE) { throw "Socket checks failed with $LASTEXITCODE" }

    .\coffee2.exe $reactor -I library -j 1 --verify --no-cc -o reactor-test.exe
    if ($LASTEXITCODE) { throw 'Reactor test compilation failed' }
    .\reactor-test.exe
    if ($LASTEXITCODE) { throw "Reactor checks failed with $LASTEXITCODE" }
    foreach ($test in 'tasks', 'task_subtrees', 'task_frame', 'async_flow', 'async_range', 'async_match', 'async_owner', 'reactor_timer', 'async_match_value', 'async_container_shapes', 'async_owner_resume', 'async_plain_frame', 'async_generic_owner', 'async_reborrow', 'async_borrow_generic', 'async_places', 'tcp_loopback', 'net_ipv6', 'tcp_ipv6', 'net_ipv6_scope', 'tcp_ipv6_scope', 'udp', 'udp_ipv6', 'dns', 'dns_host', 'dns_loopback', 'dns_cache', 'dynlib', 'http_dns', 'async_index', 'async_projection', 'time_bounds', 'http_client', 'websocket') {
        $source = Join-Path (Split-Path $net) "test_$test.cf"
        .\coffee2.exe $source -I library -j 1 --verify --no-cc -o "$test-test.exe"
        if ($LASTEXITCODE) { throw "$test compilation failed" }
        & ".\$test-test.exe"
        if ($LASTEXITCODE) { throw "$test failed with $LASTEXITCODE" }
    }
    Write-Host 'Socket readiness, tasks, timers, HTTP client and WebSocket verified'

    $project = New-Item -ItemType Directory -Path 'offline test'
    Push-Location $project.FullName
    try {
        Invoke-TeaCheck 0 @('init', 'demo')
        Invoke-TeaCheck 0 @('lock')
        Invoke-TeaCheck 0 @('test', '--locked', '-j', '1')
        $json = & $tea test --locked --json -j 1 tests/test_main.cf
        if ($LASTEXITCODE -or "$json" -cne '{"file":"tests/test_main.cf","status":"success","exit_code":0,"cached":false,"output":""}') {
            throw "Unexpected Tea JSON report: $json"
        }
        foreach ($expected in $false, $true, $false, $true) {
            $json = & $tea test --locked --json --cache -j 1 tests/test_main.cf
            if ($LASTEXITCODE -or (ConvertFrom-Json $json).cached -ne $expected) {
                throw "Unexpected Tea cache result: $json"
            }
            if ($expected) {
                Set-Content -LiteralPath 'target/test/test_main/compile.log' -Value 'stale'
            }
        }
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
    $updates = New-Item -ItemType Directory -Path 'dependency update'
    Push-Location $updates.FullName
    try {
        function New-LocalPackage([string] $Dir, [string] $Name, [string] $Version, [int] $Value) {
            $null = New-Item -ItemType Directory -Force -Path "$Dir/src"
            Set-Content "$Dir/coffee.toml" -Encoding utf8NoBOM -Value @(
                '[package]', ('name = "' + $Name + '"'), ('version = "' + $Version + '"')
            )
            Set-Content "$Dir/src/$Name.cf" -Encoding utf8NoBOM -Value @(
                'def result() -> int:', "    return $Value"
            )
        }
        New-LocalPackage 'first' lib '1.2.0' 42
        New-LocalPackage 'next version' lib '1.3.0' 43
        New-LocalPackage 'incompatible' lib '2.0.0' 44
        New-LocalPackage 'old' extra '1.0.0' 45
        New-LocalPackage 'new' extra '2.0.0' 46
        $null = New-Item -ItemType Directory -Path src
        Set-Content src/main.cf -Encoding utf8NoBOM -Value @(
            'from lib import result', 'def main() -> int:', '    return result()'
        )
        Set-Content coffee.toml -Encoding utf8NoBOM -Value @(
            '[package]', 'name = "app"', '[dependencies]',
            'lib = { path = "first", version = "^1.2.0" } # keep',
            '[test-dependencies]', 'extra = "old"'
        )
        Invoke-TeaCheck 0 @('lock')
        Invoke-TeaCheck 42 @('run', '--locked')
        $manifest = Get-Content -Raw coffee.toml
        $before = (Get-FileHash coffee.lock).Hash
        Invoke-TeaCheck 1 @('update', 'lib', '--path', 'incompatible')
        Invoke-TeaCheck 1 @('update', 'extra', '--path', 'new')
        $handle = [IO.File]::Open((Resolve-Path coffee.lock).Path, 'Open', 'Read', 'Read')
        try {
            Invoke-TeaCheck 1 @('update', 'lib', '--path', 'next version')
        } finally {
            $handle.Dispose()
        }
        if ($manifest -cne (Get-Content -Raw coffee.toml) -or $before -ne (Get-FileHash coffee.lock).Hash) {
            throw 'Failed updates changed the project'
        }
        Invoke-TeaCheck 0 @('update', 'lib', '--path', 'next version')
        Invoke-TeaCheck 0 @('update', 'extra', '--path', 'new', '--test')
        Invoke-TeaCheck 0 @('lock', '--check')
        Invoke-TeaCheck 43 @('run', '--locked')
        $want = $manifest.Replace('"first"', '"next version"').Replace('"old"', '"new"')
        if ($want -cne (Get-Content -Raw coffee.toml) -or $before -eq (Get-FileHash coffee.lock).Hash) {
            throw 'Unexpected manifest or stale lock'
        }
        if (Get-ChildItem -Force -Filter '.tea-update-*') { throw 'Update files leaked' }
        Write-Host 'Tea updates, constraints, sharing failure and locked execution verified'

        # Send a whole session on stdio. The first two versions have the
        # same contents. The third changes only the body, the fourth restores it.
        $lsp = [Diagnostics.ProcessStartInfo]::new("$kitPath\cflsp.exe")
        $lsp.WorkingDirectory = $updates.FullName
        $lsp.ArgumentList.Add('-I')
        $lsp.ArgumentList.Add('next version/src')
        $lsp.UseShellExecute = $false
        $lsp.RedirectStandardInput = $true
        $lsp.RedirectStandardOutput = $true
        $lsp.StandardInputEncoding = [Text.UTF8Encoding]::new($false)
        $lsp.StandardOutputEncoding = [Text.UTF8Encoding]::new($false)
        $service = [Diagnostics.Process]::Start($lsp)
        try {
            function Send-Frame($Message) {
                $Message.jsonrpc = '2.0'
                $body = ConvertTo-Json -Compress -Depth 10 -InputObject $Message
                $size = [Text.Encoding]::UTF8.GetByteCount($body)
                $service.StandardInput.Write("Content-Length: $size`r`n`r`n$body")
            }
            $outputTask = $service.StandardOutput.ReadToEndAsync()
            $uri = [uri]::new((Resolve-Path src/main.cf).Path).AbsoluteUri
            $src = Get-Content -Raw src/main.cf
            Send-Frame @{ id = 1; method = 'initialize'; params = @{} }
            Send-Frame @{ method = 'textDocument/didOpen'; params = @{
                textDocument = @{ uri = $uri; version = 1; languageId = 'coffee'; text = $src }
            } }
            foreach ($v in 2..4) {
                $edit = @{ text = $src }
                if ($v -gt 2) {
                    $end = if ($v -eq 3) { 19 } else { 18 }
                    $edit.text = if ($v -eq 3) { 'missing' } else { 'result()' }
                    $edit.range = @{ start = @{line=2;character=11}; end = @{line=2;character=$end} }
                }
                Send-Frame @{ method = 'textDocument/didChange'; params = @{
                    textDocument = @{ uri = $uri; version = $v }
                    contentChanges = @($edit)
                } }
            }
            Send-Frame @{ id = 3; method = 'textDocument/references'; params = @{
                textDocument = @{ uri = $uri }
                position = @{ line = 2; character = 12 }
                context = @{ includeDeclaration = $true }
            } }
            Send-Frame @{ id = 2; method = 'shutdown' }
            Send-Frame @{ method = 'exit' }
            $service.StandardInput.Close()
            if (!$service.WaitForExit(15000) -or $service.ExitCode) { throw 'Language server failed' }
            $frames = $outputTask.Result -csplit "Content-Length: [0-9]+`r`n`r`n"
            if ($frames.Count -ne 8 -or $frames[0]) { throw 'Unexpected LSP frame count' }
            foreach ($v in 1..4) {
                $reply = ConvertFrom-Json -InputObject $frames[$v + 1]
                if ($reply.method -ne 'textDocument/publishDiagnostics' -or $reply.params.version -ne $v -or
                    ($reply.params.diagnostics.Count -gt 0) -ne ($v -eq 3)) {
                    throw "Unexpected diagnostics for version $v"
                }
            }
            $refs = ConvertFrom-Json -InputObject $frames[6]
            $leaf = [uri]::new((Resolve-Path 'next version/src/lib.cf').Path).AbsoluteUri
            $uses = @($refs.result | Where-Object { $_.uri -eq $uri })
            $decl = @($refs.result | Where-Object { $_.uri -eq $leaf })
            if ($refs.id -ne 3 -or $refs.result.Count -ne 3 -or $uses.Count -ne 2 -or $decl.Count -ne 1 -or
                $uses[0].range.start.character -ne 16 -or $uses[1].range.start.character -ne 11 -or
                $decl[0].range.start.line -ne 0 -or $decl[0].range.start.character -ne 4) {
                throw "Unexpected references response $($frames[6])"
            }
            Write-Host 'LSP incremental edits, diagnostics and references verified'
        } finally {
            if (!$service.HasExited) { $service.Kill() }
            $service.Dispose()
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
    $env:PATH = $savedPath
    Pop-Location
}
