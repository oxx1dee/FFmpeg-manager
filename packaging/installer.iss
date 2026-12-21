#define MyAppName "FFmpeg Manager"
#define MyAppVersion "0.3.1"
#define MyAppPublisher "FFmpeg Manager"
#define MyAppExeName "ffmpeg-manager.exe"
#define PackageDir "..\dist\0.3.1\FFmpegManager-0.3.1-win64"

[Setup]
AppId={{8C0D4E7B-6B2A-4E6B-9F1B-7A4F3C2D9E11}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\FFmpegManager
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\dist\0.3.1
OutputBaseFilename=FFmpegManager-0.3.1-win64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\logo\logo.ico
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "contextmenu"; Description: "Добавить пункт «Открыть в FFmpeg Manager» в контекстное меню проводника"; GroupDescription: "Интеграция с проводником:"

[Files]
Source: "{#PackageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"

[Run]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--install-shell"; StatusMsg: "Добавление пункта в контекстное меню проводника..."; Flags: runhidden waituntilterminated; Tasks: contextmenu

[UninstallRun]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--uninstall-shell"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveFFmpegManagerShellIntegration"
