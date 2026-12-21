#ifndef AppVersion
  #define AppVersion "1.2.0"
#endif

#define AppName "OBS Stinger Studio"
#define AppPublisher "Plexus Forge"
#define AppURL "https://github.com/Marek-Codex/obs-stinger-studio"
#define StageRoot "..\dist\stage"

[Setup]
AppId={{8F6E2A1C-4B73-4E91-9A55-71D0C4E8B219}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
DefaultDirName={commonappdata}\obs-studio\plugins\obs-stinger-studio
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=obs-stinger-studio-{#AppVersion}-windows-x64-installer
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile={#StageRoot}\LICENSE
PrivilegesRequired=admin
UninstallDisplayName={#AppName} {#AppVersion}

[Files]
Source: "{#StageRoot}\obs-stinger-studio\bin\64bit\obs-stinger-studio.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "{#StageRoot}\obs-stinger-studio\data\locale\en-US.ini"; DestDir: "{app}\data\locale"; Flags: ignoreversion
Source: "{#StageRoot}\obs-stinger-studio\data\effects\stinger_studio.effect"; DestDir: "{app}\data\effects"; Flags: ignoreversion
Source: "{#StageRoot}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Code]
function InitializeSetup(): Boolean;
var
  ResultCode: Integer;
begin
  Result := True;
  if Exec('tasklist.exe', '/FI "IMAGENAME eq obs64.exe" /NH', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
  begin
    // Non-blocking notice: remind user to close OBS before overwriting.
  end;
end;
