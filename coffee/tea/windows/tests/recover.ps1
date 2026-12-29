# PowerShell 7 on native Windows, from an isolated --test-recovery build.
# The two executables are sufficient. All fixtures go in a new directory.
param([Parameter(Mandatory)][string] $Kit)
$ErrorActionPreference = 'Stop'
$tea = (Resolve-Path "$Kit/tea.exe").Path
$interrupt = (Resolve-Path "$Kit/tea-interrupt.exe").Path
$work = New-Item -ItemType Directory -Path (Join-Path $Kit "recover $([guid]::NewGuid())")
$pending = '.tea-update-pending'

function Invoke-Tea([int] $Expected, [string[]] $Words, [int] $StopAfter = 0) {
    $exe = $tea
    $old = $env:TEA_TEST_INTERRUPT
    try {
        if ($StopAfter) {
            $exe = $interrupt
            $env:TEA_TEST_INTERRUPT = "$StopAfter"
        }
        & $exe @Words
        if ($LASTEXITCODE -ne $Expected) {
            throw "$exe $Words returned $LASTEXITCODE, expected $Expected"
        }
    } finally {
        $env:TEA_TEST_INTERRUPT = $old
    }
}

function Write-Text([string] $Path, [string] $Text) {
    Set-Content -LiteralPath $Path -Value $Text -Encoding utf8NoBOM -NoNewline
}

function Test-Conflicts {
    $doc = Get-Content -Raw coffee.toml
    $backup = Get-Item -Force '.tea-update-*-coffee.toml.old'
    $stage = Get-Item -Force '.tea-update-*-coffee.lock'
    $hash = (Get-FileHash $backup.FullName).Hash
    Invoke-Tea 1 @('lock')
    Invoke-Tea 1 @('update', 'lib', '--path', 'old')
    Write-Text coffee.toml ($doc + '# manual edit')
    Invoke-Tea 1 @('recover')
    if ((Get-Content -Raw coffee.toml) -cne ($doc + '# manual edit')) { throw 'Lost user edit' }
    Write-Text coffee.toml $doc
    $null = New-Item -ItemType HardLink -Path alias -Target $backup.FullName
    Invoke-Tea 1 @('recover')
    Remove-Item alias
    Move-Item -LiteralPath $stage.FullName -Destination saved
    $null = New-Item -ItemType Junction -Path $stage.FullName -Target (Resolve-Path old).Path
    Invoke-Tea 1 @('recover')
    Remove-Item -LiteralPath $stage.FullName
    Move-Item saved $stage.FullName
    $record = (Resolve-Path $pending).Path
    $bytes = [IO.File]::ReadAllBytes($record)
    $bytes[-1] = $bytes[-1] -bxor 1
    [IO.File]::WriteAllBytes($record, $bytes)
    Invoke-Tea 1 @('recover')
    $bytes[-1] = $bytes[-1] -bxor 1
    [IO.File]::WriteAllBytes($record, $bytes)
    Move-Item $pending saved
    Copy-Item saved $pending
    Invoke-Tea 1 @('recover')
    Write-Text $pending 'not a journal'
    Invoke-Tea 1 @('recover')
    Remove-Item $pending
    Move-Item saved $pending
    if ((Get-FileHash $backup.FullName).Hash -ne $hash) { throw 'Damaged backup' }
}

Push-Location $work.FullName
try {
    # Selection flags do not change write intent. A read-only check remains
    # available while a recovery journal blocks every lock writer.
    $guard = New-Item -ItemType Directory -Path 'lock guard'
    Push-Location $guard.FullName
    try {
        Invoke-Tea 0 @('init', 'guard')
        Invoke-Tea 0 @('lock')
        $hash = (Get-FileHash coffee.lock).Hash
        Write-Text $pending 'not a journal'
        Invoke-Tea 0 @('lock', '--check')
        Invoke-Tea 1 @('lock', '--target=x86_64-windows')
        Invoke-Tea 1 @('lock', '--no-default-features')
        if ((Get-FileHash coffee.lock).Hash -ne $hash) { throw 'Changed lock during recovery' }
    } finally {
        Pop-Location
    }
    Invoke-Tea 2 @('recover', '--force')
    Write-Text '.tea-update-123-coffee.toml.old' 'unrelated'
    Invoke-Tea 0 @('recover')
    if ((Get-Content -Raw '.tea-update-123-coffee.toml.old') -cne 'unrelated') { throw 'Guessed backup' }
    foreach ($locked in $true, $false) {
        # Journal, manifest backup, manifest install, [lock backup], lock install.
        $last = 4 + [int]$locked
        foreach ($step in 1..$last) {
            $case = New-Item -ItemType Directory -Path "case $locked $step"
            Push-Location $case.FullName
            try {
                $null = New-Item -ItemType Directory -Path src, old/src, new/src -Force
                Write-Text src/main.cf "def main() -> int:`n    return 0`n"
                foreach ($lib in 'old', 'new') {
                    Write-Text "$lib/coffee.toml" "[package]`nname = `"lib`"`n"
                    Write-Text "$lib/src/lib.cf" "def value() -> int:`n    return 1`n"
                }
                $before = "[package]`nname = `"app`"`n[dependencies]`nlib = `"old`"`n"
                Write-Text coffee.toml $before
                if ($locked) {
                    Invoke-Tea 0 @('lock')
                    $oldHash = (Get-FileHash coffee.lock).Hash
                }
                Invoke-Tea 86 @('update', 'lib', '--path', 'new') $step
                if (!(Test-Path $pending)) { throw 'Journal missing after interruption' }
                if ($locked -and $step -eq 3) { Test-Conflicts }
                if ($locked -and $step -eq 4) { Invoke-Tea 86 @('recover') 2 }
                Invoke-Tea 0 @('recover')
                Invoke-Tea 0 @('recover')
                if ($step -eq $last) {
                    $before = $before.Replace('"old"', '"new"')
                    Invoke-Tea 0 @('lock', '--check')
                } elseif ($locked) {
                    if ((Get-FileHash coffee.lock).Hash -ne $oldHash) { throw 'Lock changed' }
                } elseif (Test-Path coffee.lock) {
                    throw 'Unexpected lock'
                }
                if ((Get-Content -Raw coffee.toml) -cne $before) { throw 'Wrong manifest' }
                if (Get-ChildItem -Force -Filter '.tea-update-*') { throw 'Leaked transaction files' }
            } finally {
                Pop-Location
            }
        }
    }
    Write-Host 'Windows Tea recovery passed (9 interrupted updates, 1 interrupted recovery)'
} finally {
    Pop-Location
}
