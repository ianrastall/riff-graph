# Exports the playable Windows build to dist\. Run build.ps1 first.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\tools\enter.ps1"
$dll = "$PSScriptRoot\game\addons\riff_engine\bin\riff_engine.dll"
if (!(Test-Path -LiteralPath $dll)) { throw 'Run build.ps1 first.' }
New-Item -ItemType Directory -Force "$PSScriptRoot\dist" | Out-Null
$exe = "$PSScriptRoot\dist\RiffGraph.exe"
$started = Get-Date
& $env:GODOT --headless --path "$PSScriptRoot\game" --export-release 'Windows' '../dist/RiffGraph.exe'
# Godot can report success after a failed export, so look at what it made.
if ($LASTEXITCODE -or !(Test-Path -LiteralPath $exe) -or (Get-Item -LiteralPath $exe).LastWriteTime -lt $started) { throw 'Export failed.' }
if ((Get-FileHash $dll).Hash -ne (Get-FileHash "$PSScriptRoot\dist\riff_engine.dll").Hash) { throw 'The export holds another sound engine.' }
Get-ChildItem "$PSScriptRoot\dist" | Select-Object Name, Length
