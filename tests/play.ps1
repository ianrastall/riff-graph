# Plays the whole game with simulated mouse and keys, in a real window nobody sees. Pictures go to build\pictures.
param([string]$Resolution = '1280x720', [string]$Pictures)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\tools\enter.ps1"
$game = (Resolve-Path "$PSScriptRoot\..\game").Path
if (!$Pictures) { $Pictures = "$PSScriptRoot\..\build\pictures-$Resolution" }
$Pictures = (New-Item -ItemType Directory -Force $Pictures).FullName
$program = $env:GODOT -replace '_console(?=\.exe$)', ''        # the console program only starts this one
& "$PSScriptRoot\..\tools\hidden.ps1" -Program $program -Log "$Pictures\log.txt" `
    -Arguments "--path `"$game`" --audio-driver Dummy --resolution $Resolution --script tests/playtest.gd -- `"$Pictures`""
$code = $LASTEXITCODE
$log = Get-Content "$Pictures\log.txt"
$log | Where-Object { $_ -match '^(ok|FAIL|FAILED|all passed|window|ERROR|SCRIPT ERROR)' }
if ($code -or $log -notcontains 'all passed' -or $log -match 'SCRIPT ERROR') { throw "The play test failed (exit code $code). See $Pictures\log.txt" }
