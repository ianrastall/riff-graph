; Installs Riff Graph for the current user. Made by build.ps1, which supplies Version and Payload.
; With /DTest it has a name, identity and file type of its own and keeps its shortcut in its own folder,
; so that a trial never touches the real one or the Start menu.
#ifdef Test
  #define Name "Riff Graph Test"
  #define Id "6E1B7C52-0E0B-4C52-9D57-3B8C0F4D2A91"
  #define Model "Oberon.RiffGraph.Test"
  #define Start "{app}\start"
  #define Ext ".riffgraphtest"
#else
  #define Name "Riff Graph"
  #define Id "A4D9F3E8-71C6-4B0E-8A25-C95E1D7046BF"
  #define Model "Oberon.RiffGraph"
  #define Start "{userprograms}"
  #define Ext ".riffgraph"
#endif

[Setup]
; The AppId never changes, so that a new version updates the one that is there.
AppId={{{#Id}}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=Oberon
VersionInfoVersion={#Version}
UninstallDisplayName={#Name}
UninstallDisplayIcon={app}\RiffGraph.exe
DefaultDirName={localappdata}\Programs\{#Name}
DisableProgramGroupPage=yes
DisableDirPage=auto
DisableReadyPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputBaseFilename={#StringChange(Name, " ", "")}Setup
SetupIconFile=..\game\icon.ico
WizardStyle=modern dark windows11
; The game holds this while it is open. Setup and removal ask to close it first.
AppMutex={#Model}
CloseApplications=no
ChangesAssociations=yes
SolidCompression=yes
#ifdef Test
Compression=lzma2/fast
#else
Compression=lzma2/max
#endif

; What an earlier version had and this one has not
[InstallDelete]
Type: filesandordirs; Name: "{app}\licences"

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{#Start}\{#Name}"; Filename: "{app}\RiffGraph.exe"; WorkingDir: "{app}"; AppUserModelID: "{#Model}"; Comment: "Snap riffs onto graph paper"

; Songs open with a double click. What follows "--" is for the game and not for Godot.
[Registry]
Root: HKCU; Subkey: "Software\Classes\{#Model}.Song"; ValueType: string; ValueData: "Riff Graph song"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\{#Model}.Song\DefaultIcon"; ValueType: string; ValueData: "{app}\RiffGraph.exe,0"
Root: HKCU; Subkey: "Software\Classes\{#Model}.Song\shell\open\command"; ValueType: string; ValueData: """{app}\RiffGraph.exe"" -- ""%1"""
Root: HKCU; Subkey: "Software\Classes\{#Ext}"; ValueType: string; ValueData: "{#Model}.Song"; Flags: uninsdeletevalue uninsdeletekeyifempty

[Run]
Filename: "{app}\RiffGraph.exe"; Description: "Open {#Name}"; Flags: postinstall nowait skipifsilent

; Songs stay when the game is removed: they are wherever they were saved. So does unsaved work, in %APPDATA%\Riff Graph.
