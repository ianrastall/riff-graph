# Installs, starts, updates and removes a trial version in a scratch folder. Nothing appears on the screen or in the Start menu.
# Uses what is in dist\: run package.ps1 first.
$ErrorActionPreference = 'Stop'
$base = (Resolve-Path "$PSScriptRoot\..").Path
$work = "$base\build\trial-$([guid]::NewGuid())"
New-Item -ItemType Directory -Path "$work\profile\Riff Graph\recovery" | Out-Null
$app = "$work\app"
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6E1B7C52-0E0B-4C52-9D57-3B8C0F4D2A91}_is1'
$classes = 'HKCU:\Software\Classes'
$script:bad = 0
function Assert($what, [bool]$ok) { if ($ok) { "ok    $what" } else { $script:bad++; "FAIL  $what" } }
function Invoke-Quietly($program, $arguments) { (Start-Process $program $arguments -PassThru -Wait -WindowStyle Hidden).ExitCode }
# Without developer tools on the path, as on another computer, and on a desktop of its own.
function Invoke-Game($arguments) {
    $before = $env:Path, $env:APPDATA
    try {
        $env:APPDATA = "$work\profile"        # never the player's own unsaved work
        $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
        & "$base\tools\hidden.ps1" -Program "$app\RiffGraph.exe" -Arguments $arguments -Log "$work\log.txt" -Seconds 40 | Out-Null
        $LASTEXITCODE
    } finally { $env:Path, $env:APPDATA = $before }
}
$setup = & "$PSScriptRoot\build.ps1" -Trial -Out $work | Select-Object -Last 1
$quiet = "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR=`"$app`""
try {
    $mutex = [Threading.Mutex]::new($false, 'Oberon.RiffGraph.Test')
    $code = Invoke-Quietly $setup $quiet
    Assert 'refuses while the game is open' ($code -ne 0 -and !(Test-Path "$app\RiffGraph.exe"))
    $mutex.Dispose()

    Assert 'installs' ((Invoke-Quietly $setup $quiet) -eq 0 -and (Test-Path "$app\RiffGraph.exe") -and (Test-Path "$app\riff_engine.dll"))
    foreach ($f in 'LICENSE.txt', 'NOTICE.md', 'Recordings.md', 'Godot.txt', 'godot-cpp.txt') { Assert "licences\$f" (Test-Path "$app\licences\$f") }
    $info = (Get-Item "$app\RiffGraph.exe").VersionInfo
    $entry = Get-ItemProperty $key
    Assert 'the program says what it is' ($info.ProductName -eq 'Riff Graph' -and $info.ProductVersion -match '^\d+\.\d+\.\d+')
    Assert 'is listed among the installed apps' ($entry.DisplayName -eq 'Riff Graph Test' -and $info.ProductVersion.StartsWith($entry.DisplayVersion))
    $link = (New-Object -ComObject WScript.Shell).CreateShortcut("$app\start\Riff Graph Test.lnk")
    Assert 'the shortcut opens it' ($link.TargetPath -eq "$app\RiffGraph.exe" -and $link.WorkingDirectory -eq $app)
    $folder = (New-Object -ComObject Shell.Application).Namespace("$app\start")
    Assert 'the shortcut has its identity' ($folder.ParseName('Riff Graph Test.lnk').ExtendedProperty('System.AppUserModel.ID') -eq 'Oberon.RiffGraph.Test')

    Assert 'starts, in a real window, and is heard' ((Invoke-Game '--audio-driver Dummy -- --check') -eq 0)
    $song = "$work\Été & fils 1.riffgraph"
    Set-Content -LiteralPath $song -Encoding utf8NoBOM '{"app":"Riff Graph","version":1,"muted":[false,false,false,false],"blocks":[{"track":1,"bar":1,"riff":1}]}'
    $type = (Get-Item "$classes\.riffgraphtest").GetValue('')
    $command = (Get-Item "$classes\$type\shell\open\command").GetValue('')
    Assert 'songs belong to it' ($command -eq "`"$app\RiffGraph.exe`" -- `"%1`"")
    Assert 'opens a song as Explorer would' ((Invoke-Game ('--audio-driver Dummy ' + ($command -replace '^"[^"]+" ', '').Replace('%1', $song) + ' --check')) -eq 0)
    Assert 'a song that is not there is not taken for opened' ((Invoke-Game "--audio-driver Dummy -- `"$work\gone.riffgraph`" --check") -eq 1)

    $copy = "$work\profile\Riff Graph\recovery\recovery-0.riffgraph"
    Set-Content -LiteralPath $copy -Encoding utf8NoBOM '{"path":"D:/Lost.riffgraph","app":"Riff Graph","version":1,"muted":[false,false,false,false],"blocks":[{"track":1,"bar":1,"riff":1}]}'
    $code = Invoke-Game '--audio-driver Dummy -- --check'
    Assert 'brings back work that was lost' ($code -eq 0 -and (Get-Content "$work\log.txt") -contains 'song: Lost (not saved)' -and (Test-Path $copy))

    # An update repairs what is damaged and clears out what is old.
    Remove-Item "$app\riff_engine.dll"
    Set-Content "$app\licences\old.txt" 'x'
    Assert 'updates' ((Invoke-Quietly $setup $quiet) -eq 0 -and (Test-Path "$app\riff_engine.dll") -and !(Test-Path "$app\licences\old.txt"))

    $mutex = [Threading.Mutex]::new($false, 'Oberon.RiffGraph.Test')
    Invoke-Quietly "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' | Out-Null
    Assert 'is not removed while it is open' (Test-Path "$app\RiffGraph.exe")
    $mutex.Dispose()
    Invoke-Quietly "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' | Out-Null
    for ($i = 0; $i -lt 50 -and (Test-Path $app); $i++) { Start-Sleep -Milliseconds 200 }
    Assert 'is removed completely' (!(Test-Path $app) -and !(Test-Path $key) -and !(Test-Path "$classes\$type") -and !(Test-Path "$classes\.riffgraphtest"))
    Assert 'songs and unsaved work stay' ((Test-Path -LiteralPath $song) -and (Test-Path $copy))
} finally {
    if (Test-Path "$app\unins000.exe") { Invoke-Quietly "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' | Out-Null; Start-Sleep 2 }
    Remove-Item -LiteralPath $work -Recurse -ErrorAction SilentlyContinue
}
if ($script:bad) { throw "$($script:bad) failed." }
'All as expected.'
