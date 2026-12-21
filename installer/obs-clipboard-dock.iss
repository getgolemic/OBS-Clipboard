; ClipBoard Dock for OBS: Windows installer (Inno Setup 6.4 or newer).
; Build the plugin first (see the README), then:
;   ISCC installer\obs-clipboard-dock.iss
; /DTEST builds a copy that installs into a scratch folder without admin
; rights, so the installer can be tried without touching a real OBS.

#define AppName "ClipBoard Dock for OBS"
#define AppVersion "1.0.0"
#ifndef SourceRoot
  #define SourceRoot "..\release\obs-clipboard-dock"
#endif

[Setup]
#ifdef TEST
AppId=obs-clipboard-dock-test
AppName={#AppName} (test)
DefaultDirName={#TEST}
PrivilegesRequired=lowest
OutputBaseFilename=test-setup
#else
AppId={{7B0E3C52-2D0B-4C0E-9E57-6C1B0A5D41F8}
AppName={#AppName}
DefaultDirName={commonappdata}\obs-studio\plugins\obs-clipboard-dock
PrivilegesRequired=admin
OutputBaseFilename=obs-clipboard-dock-{#AppVersion}-windows-x64-setup
#endif
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Keystar
AppPublisherURL=https://github.com/getgolemic/OBS-Clipboard
AppSupportURL=https://github.com/getgolemic/OBS-Clipboard/issues
VersionInfoVersion={#AppVersion}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; OBS only looks in this one folder, so there is nothing to choose.
DisableDirPage=yes
UsePreviousAppDir=no
DisableProgramGroupPage=yes
DisableWelcomePage=no
OutputDir=..\release
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=no
UninstallDisplayName={#AppName}
UninstallFilesDir={app}\uninstall

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel2=This adds the ClipBoard dock to OBS Studio.%n%nPlease close OBS before you continue.
FinishedLabel=ClipBoard is installed.%n%nOpen OBS and turn on Docks > ClipBoard.
FinishedLabelNoIcons=ClipBoard is installed.%n%nOpen OBS and turn on Docks > ClipBoard.

[InstallDelete]
; Clears the files of an older version or a manual install. Notes are kept
; elsewhere (%APPDATA%\obs-studio\plugin_config) and are never touched.
Type: filesandordirs; Name: "{app}\data\locale"
Type: files; Name: "{app}\bin\64bit\obs-clipboard-dock.dll"

[Files]
Source: "{#SourceRoot}\bin\64bit\obs-clipboard-dock.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "{#SourceRoot}\data\locale\*.ini"; DestDir: "{app}\data\locale"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Code]
function ObsIsRunning: Boolean;
var
  Locator, Service, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name = "obs64.exe"');
    Result := Found.Count > 0;
  except
    Log('Could not check for a running OBS: ' + GetExceptionMessage);
  end;
end;

// OBS is never closed for the user: they may be live.
function WaitForObsToClose: Boolean;
begin
  Result := True;
  while ObsIsRunning do
    if SuppressibleMsgBox('OBS is open. Please close it, then click Retry.',
      mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY then
    begin
      Result := False;
      Exit;
    end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  if not WaitForObsToClose then
    Result := 'OBS is still open. Close OBS, then run this installer again.';
end;

function InitializeUninstall: Boolean;
begin
  Result := WaitForObsToClose;
end;
