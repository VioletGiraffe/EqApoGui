#define MyAppName "EqApoGui"
#define MyAppPublisher "VioletGiraffe"
#define MyAppExeName "EqApoGui.exe"
; The version is edited in src\version.h; the exe gets it from there
#define MyAppVersion GetVersionNumbersString(AddBackslash(SourcePath) + "build\installer\deploy\" + MyAppExeName)
#define ShortcutName "Eq APO Profile Selector"

[Setup]
AppId={#MyAppName}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
VersionInfoVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
UsePreviousAppDir=yes
OutputDir=.
OutputBaseFilename=EqApoGuiSetup
SetupIconFile=src\res\app-icon.ico
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible
PrivilegesRequired=admin
UninstallDisplayIcon={app}\{#MyAppExeName}

SolidCompression=true
LZMANumBlockThreads=4
Compression=lzma2/ultra64
LZMAUseSeparateProcess=yes
LZMABlockSize=8192

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "build\installer\deploy\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs
Source: "build\installer\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall
Source: "LICENSE"; DestDir: "{app}"
Source: "NOTICE"; DestDir: "{app}"
Source: "3rdparty\kissfft\LICENSE"; DestDir: "{app}\licenses\KISS FFT"
; The texts of the licenses the syntax-highlighting library and its definitions name
Source: "code-editor\3rdparty\kde\syntax-highlighting\LICENSES\*"; DestDir: "{app}\licenses\KSyntaxHighlighting"

[Icons]
Name: "{group}\{#ShortcutName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#ShortcutName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Installing Visual C++ Runtime..."; Flags: waituntilterminated
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent