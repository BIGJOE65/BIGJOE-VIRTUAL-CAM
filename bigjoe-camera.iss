#define AppVersion "0.2.0"

[Setup]
AppId={{C9F61A4C-399E-4C5D-9C97-FDB649A63F18}
AppName=BIGJOE Virtual Camera
AppVersion={#AppVersion}
AppPublisher=BIGJOE
DefaultDirName={localappdata}\Programs\BIGJOE Virtual Camera
DefaultGroupName=BIGJOE Virtual Camera
UninstallDisplayName=BIGJOE Virtual Camera
OutputDir=release
OutputBaseFilename=BIGJOE-Virtual-Camera-Setup-{#AppVersion}
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=lowest
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "mf-build\Release\BigjoeVirtualCameraSetup.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "mf-build\Release\BigjoeCameraActivation.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Register BIGJOE Virtual Camera"; Filename: "{app}\BigjoeVirtualCameraSetup.exe"; Parameters: "--install"
Name: "{group}\Uninstall BIGJOE Virtual Camera"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\BigjoeVirtualCameraSetup.exe"; Parameters: "--install"; Description: "Register BIGJOE Virtual Camera and enter the receiver token"; Flags: postinstall skipifsilent runasoriginaluser

[Code]
function InitializeUninstall(): Boolean;
var
  ResultCode: Integer;
begin
  Result := True;
  if FileExists(ExpandConstant('{app}\BigjoeVirtualCameraSetup.exe')) then begin
    if not Exec(ExpandConstant('{app}\BigjoeVirtualCameraSetup.exe'), '--uninstall',
      ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, ResultCode) then
      ResultCode := -1;
    if ResultCode <> 0 then begin
      MsgBox('Camera removal failed. The installed files were kept so you can retry safely.',
        mbError, MB_OK);
      Result := False;
    end;
  end;
end;
