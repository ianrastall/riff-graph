# Makes RiffGraphSetup.exe from a Release build that passed its tests.
# -Trial uses what is in dist\ and makes an installer with a name and identity of its own, for installer\test.ps1.
[CmdletBinding()]
param([switch]$Trial, [string]$Out)
$ErrorActionPreference = 'Stop'
$base = (Resolve-Path "$PSScriptRoot\..").Path
if (!$Out) { $Out = $base }
if (!$Trial) {
    & "$base\build.ps1" | Out-Host
    & "$base\package.ps1" | Out-Host
}
$version = (Get-Item -LiteralPath "$base\dist\RiffGraph.exe").VersionInfo.ProductVersion
$stated = [regex]::Match((Get-Content -Raw "$base\game\project.godot"), 'config/version="([\d.]+)"').Groups[1].Value
if ($version -notmatch '^\d+\.\d+\.\d+' -or !$version.StartsWith($stated)) { throw "dist\ has version '$version', the source '$stated'." }
$stage = "$base\build\payload-$([guid]::NewGuid())"
try {
    New-Item -ItemType Directory -Path "$stage\licences" | Out-Null
    Copy-Item -LiteralPath "$base\dist\RiffGraph.exe", "$base\dist\riff_engine.dll" -Destination $stage
    Copy-Item -LiteralPath "$base\LICENSE" -Destination "$stage\licences\LICENSE.txt"
    Copy-Item -LiteralPath "$base\NOTICE.md" -Destination "$stage\licences"
    Copy-Item -LiteralPath "$base\assets\samples\SOURCES.md" -Destination "$stage\licences\Recordings.md"
    Copy-Item -Path "$PSScriptRoot\licences\*.txt" -Destination "$stage\licences"
    $iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (!$iscc) { throw 'Inno Setup 6 is needed.' }
    $defines = @("/DVersion=$stated", "/DPayload=$stage")
    if ($Trial) { $defines += '/DTest' }
    & $iscc /Q "/O$Out" @defines "$PSScriptRoot\RiffGraph.iss" | Out-Host
    if ($LASTEXITCODE) { throw 'The installer could not be made.' }
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse }
}
if ($Trial) { "$Out\RiffGraphTestSetup.exe" } else { "$Out\RiffGraphSetup.exe" }
