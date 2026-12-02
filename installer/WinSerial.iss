; SPDX-License-Identifier: MIT
; WinSerial installer (Inno Setup 6). Per-user install, no admin rights needed (docs/PLAN.md, 7.2).
;
; Built by scripts\package.ps1 (locally and in the release workflow):
;   ISCC.exe /DAppVersion=2.0.0 /DAppVersionNumeric=2.0.0 /DBuildDir=<build>\Release /DOutputDir=<dist> installer\WinSerial.iss
;
; Upgrade from 1.x: 1.x was installed for all users in Program Files. A per-user setup cannot
; remove that silently, so it offers to run 1.x's uninstaller (Windows asks for administrator
; rights) and stops if the user says no: otherwise two WinSerial.exe would end up on the PATH.
; WinSerial.exe --wt-install then removes the profile 1.x added to Windows Terminal's settings.json,
; if 1.x's uninstaller left it there, and puts back the picker's entry if 1.x's uninstaller removed it.

#ifndef AppVersion
  #error AppVersion is required (/DAppVersion=X.Y.Z[-suffix])
#endif
#ifndef AppVersionNumeric
  #define AppVersionNumeric AppVersion
#endif
#ifndef BuildDir
  #define BuildDir "..\build\Release"
#endif
#ifndef OutputDir
  #define OutputDir "..\build\dist"
#endif

#define AppName "WinSerial"
#define AppExe "WinSerial.exe"
#define AppUrl "https://github.com/winserial/WinSerial"
; Shown as the publisher in Settings > Apps; same holder as LICENSE.
#define AppPublisher "winserial"
; Same AppId as 1.x: links upgrades and the uninstaller. Never change it.
#define AppIdText "{AAB33D77-6BAE-4620-837D-BAD09C437110}"

[Setup]
AppId={{#AppIdText}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
VersionInfoVersion={#AppVersionNumeric}
AppPublisher={#AppPublisher}
AppCopyright=Copyright (c) 2026 {#AppPublisher}
VersionInfoCompany={#AppPublisher}
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
DefaultDirName={localappdata}\Programs\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ChangesEnvironment=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=WinSerial-setup-{#AppVersion}
SetupIconFile=..\assets\icons\WinSerial.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
LicenseFile=..\LICENSE
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Tasks]
Name: "addtopath"; Description: "Add WinSerial to my PATH (run ""winserial"" from any terminal)"
Name: "wtprofiles"; Description: "Add WinSerial and my profiles to the Windows Terminal menu"

[Files]
Source: "{#BuildDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\highlight-rules.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "..\docs\profiles.md"; DestDir: "{app}\docs"; Flags: ignoreversion

[Icons]
Name: "{group}\WinSerial"; Filename: "{app}\{#AppExe}"; Comment: "Serial port terminal for Windows"
Name: "{group}\WinSerial documentation"; Filename: "{app}\README.md"

[Run]
; Writes the Windows Terminal fragment with this install's path (updates it on upgrade), and
; removes the profile 1.x added to settings.json.
Filename: "{app}\{#AppExe}"; Parameters: "--wt-install"; Tasks: wtprofiles; Flags: runhidden waituntilterminated; StatusMsg: "Adding WinSerial to Windows Terminal..."
; Runs the exe itself, not "wt -p WinSerial": a Windows Terminal that was already running has not
; read the new fragment yet.
Filename: "{code:WtExe}"; Parameters: "-d ""{%USERPROFILE}"" ""{app}\{#AppExe}"""; Description: "Open WinSerial in Windows Terminal"; Check: HasWindowsTerminal; Flags: nowait postinstall skipifsilent
Filename: "{app}\{#AppExe}"; WorkingDir: "{%USERPROFILE}"; Description: "Open WinSerial"; Check: not HasWindowsTerminal; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\{#AppExe}"; Parameters: "--wt-uninstall"; Flags: runhidden waituntilterminated; RunOnceId: "WtUninstall"

; Profiles, history and highlight rules (%APPDATA%\WinSerial) are kept on uninstall, like most
; apps; delete them by hand to remove everything.

[Code]
const
  EnvKey = 'Environment';
  OldUninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AppIdText}_is1';

function WtExe(Param: string): string;
begin
  Result := ExpandConstant('{localappdata}\Microsoft\WindowsApps\wt.exe');
end;

function HasWindowsTerminal(): Boolean;
begin
  Result := FileExists(WtExe(''));
end;

// ---- WinSerial 1.x, installed for all users (HKLM) ----

// Uninstaller command of a WinSerial installed for all users, or '' (64-bit and 32-bit views).
function OldUninstaller(var Location: string): string;
var
  Cmd: string;
begin
  Result := '';
  Location := '';
  if RegQueryStringValue(HKLM64, OldUninstallKey, 'UninstallString', Cmd) or
     RegQueryStringValue(HKLM32, OldUninstallKey, 'UninstallString', Cmd) then
  begin
    Result := RemoveQuotes(Cmd);
    if not RegQueryStringValue(HKLM64, OldUninstallKey, 'InstallLocation', Location) then
      RegQueryStringValue(HKLM32, OldUninstallKey, 'InstallLocation', Location);
  end;
end;

function OldInstallPresent(): Boolean;
var
  Location: string;
begin
  Result := OldUninstaller(Location) <> '';
end;

// Runs 1.x's uninstaller (Windows asks for administrator rights) and waits until it is gone.
function RemoveOldInstall(Uninstaller: string): Boolean;
var
  Code, Waited: Integer;
begin
  Result := False;
  if not FileExists(Uninstaller) then
  begin
    Log('1.x uninstaller not found: ' + Uninstaller);
    exit;
  end;
  // ShellExec, not Exec: it can start a program that needs elevation.
  if not ShellExec('', Uninstaller, '/SILENT /NORESTART /SUPPRESSMSGBOXES', '', SW_SHOW,
                   ewWaitUntilTerminated, Code) then
  begin
    Log('1.x uninstaller did not start (' + IntToStr(Code) + ': ' + SysErrorMessage(Code) + ')');
    exit;
  end;
  // The uninstaller may hand over to a copy of itself and return early: wait for its key to go.
  Waited := 0;
  while OldInstallPresent() and (Waited < 120000) do
  begin
    Sleep(500);
    Waited := Waited + 500;
  end;
  Result := not OldInstallPresent();
end;

function InitializeSetup(): Boolean;
var
  Uninstaller, Location: string;
begin
  Result := True;
  Uninstaller := OldUninstaller(Location);
  if Uninstaller = '' then
    exit;
  if Location = '' then
    Location := ExtractFileDir(Uninstaller);
  // Silent installs (/SILENT, /VERYSILENT) get the default answer: No, so setup stops.
  if SuppressibleMsgBox('WinSerial 1.x is installed for all users in:' + #13#10 + Location + #13#10#13#10 +
       'WinSerial 2 installs for your account only, so 1.x must be removed first. ' +
       'Your profiles and settings are kept.' + #13#10#13#10 +
       'Remove WinSerial 1.x now? Windows will ask for administrator rights.',
       mbConfirmation, MB_YESNO, IDNO) <> IDYES then
  begin
    SuppressibleMsgBox('Setup stopped: WinSerial 1.x is still installed.' + #13#10#13#10 +
      'Uninstall it from Settings > Apps (or run this setup again and choose Yes), then install WinSerial 2.',
      mbInformation, MB_OK, IDOK);
    Log('Stopped: WinSerial 1.x is installed for all users and was not removed');
    Result := False;
    exit;
  end;
  if not RemoveOldInstall(Uninstaller) then
  begin
    SuppressibleMsgBox('WinSerial 1.x was not removed, so setup stops.' + #13#10#13#10 +
      'Uninstall it from Settings > Apps, then run this setup again.', mbError, MB_OK, IDOK);
    Result := False;
  end;
end;

// ---- PATH (user) ----

function PathContains(PathValue, Dir: string): Boolean;
begin
  Result := Pos(';' + Uppercase(Dir) + ';', ';' + Uppercase(PathValue) + ';') > 0;
end;

// The user PATH is usually REG_EXPAND_SZ (contains %VARS%): keep that type when writing it back.
procedure AddToPath(Dir: string);
var
  Value: string;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Value) then
    Value := '';
  if PathContains(Value, Dir) then
    exit;
  if (Value <> '') and (Copy(Value, Length(Value), 1) <> ';') then
    Value := Value + ';';
  RegWriteExpandStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Value + Dir);
end;

procedure RemoveFromPath(Dir: string);
var
  Value: string;
  P: Integer;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Value) then
    exit;
  Value := ';' + Value + ';';
  P := Pos(';' + Uppercase(Dir) + ';', Uppercase(Value));
  if P = 0 then
    exit;
  Delete(Value, P, Length(Dir) + 1);
  while Pos(';;', Value) > 0 do
    StringChangeEx(Value, ';;', ';', True);
  if Copy(Value, 1, 1) = ';' then
    Delete(Value, 1, 1);
  if Copy(Value, Length(Value), 1) = ';' then
    Delete(Value, Length(Value), 1);
  RegWriteExpandStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Value);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('addtopath') then
    AddToPath(ExpandConstant('{app}'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    RemoveFromPath(ExpandConstant('{app}'));
end;
