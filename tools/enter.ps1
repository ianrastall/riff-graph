# Dot-sourced by the build scripts: finds the C++ tools and Godot.
$here = (Resolve-Path "$PSScriptRoot\..").Path
foreach ($file in "$here\..\local.ps1", "$here\local.ps1") {
    if (Test-Path -LiteralPath $file) { . $file }        # paths of this computer
}
if (!(Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = if (Test-Path -LiteralPath $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
    if (!$vs) { throw 'No Visual Studio C++ tools found.' }
    & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
}
if (!$env:GODOT -or !(Test-Path -LiteralPath $env:GODOT)) { throw 'Set GODOT to the console program of Godot 4.8 (Godot_v4.8-stable_win64_console.exe).' }
