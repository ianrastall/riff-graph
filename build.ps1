# Builds the sound engine and the Godot extension, then runs the tests that need no window.
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\tools\enter.ps1"
$preset = "windows-msvc-$($Configuration.ToLowerInvariant())"
Push-Location $PSScriptRoot
try {
    foreach ($step in { cmake --preset $preset }, { cmake --build --preset $preset }, { ctest --preset $preset }) {
        & $step
        if ($LASTEXITCODE) { throw "Failed: $step" }
    }
} finally { Pop-Location }
