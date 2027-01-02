# Plays the whole game with simulated mouse and keys, in real windows nobody sees. Pictures go to build\pictures.
# Its parts do not depend on each other and run at the same time, each in a game of its own.
param([string]$Resolution = '1280x720', [string]$Pictures, [string[]]$Parts = @('basics', 'views', 'files', 'sounds', 'swaps', 'long'))
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\tools\enter.ps1"
$game = (Resolve-Path "$PSScriptRoot\..\game").Path
if (!$Pictures) { $Pictures = "$PSScriptRoot\..\build\pictures-$Resolution" }
$Pictures = (New-Item -ItemType Directory -Force $Pictures).FullName
$program = $env:GODOT -replace '_console(?=\.exe$)', ''        # the console program only starts this one
$hidden = (Resolve-Path "$PSScriptRoot\..\tools\hidden.ps1").Path
$codes = $Parts | ForEach-Object -ThrottleLimit 6 -Parallel {
    & $using:hidden -Program $using:program -Log "$using:Pictures\log-$_.txt" `
        -Arguments "--path `"$using:game`" --audio-driver Dummy --resolution $using:Resolution --script tests/playtest.gd -- `"$using:Pictures`" $_" | Out-Host
    [pscustomobject]@{ Part = $_; Code = $LASTEXITCODE }
}
$bad = @()
foreach ($one in $codes) {
    $log = Get-Content "$Pictures\log-$($one.Part).txt"
    "== $($one.Part)"
    $log | Where-Object { $_ -match '^(ok|FAIL|FAILED|all passed|window|ERROR|SCRIPT ERROR)' }
    if ($one.Code -or $log -notcontains 'all passed' -or $log -match 'SCRIPT ERROR') { $bad += $one.Part }
}
if ($bad -or @($codes).Count -ne $Parts.Count) { throw "The play test failed: $($bad -join ', '). See $Pictures\log-*.txt" }
