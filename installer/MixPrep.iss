; Makes MixPrep-Setup.exe with Inno Setup 6.7 or later, from a finished build:
;     ISCC installer\MixPrep.iss
#define Program "..\build\MixPrepApp_artefacts\Release\MixPrep.exe"
#define Version RemoveFileExt(GetVersionNumbersString(AddBackslash(SourcePath) + Program))
#define Home "https://github.com/bennhinn/mixprep"

[Setup]
; Never change this: it is how Windows knows that a new version replaces the old one.
AppId={{6C0B7B53-0E0B-4B0C-9C52-6A6B2F6E1D47}
AppName=MixPrep
AppVersion={#Version}
AppVerName=MixPrep {#Version}
AppPublisher=MixPrep
AppPublisherURL={#Home}
AppSupportURL={#Home}/issues
VersionInfoVersion={#Version}
UninstallDisplayName=MixPrep
UninstallDisplayIcon={app}\MixPrep.exe
SetupIconFile=..\app\icon\MixPrep.ico
OutputDir=..\out-installer
OutputBaseFilename=MixPrep-Setup
Compression=lzma2/max
SolidCompression=yes

; For this Windows user only, so no administrator has to allow it.
PrivilegesRequired=lowest
DefaultDirName={autopf}\MixPrep
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; An open MixPrep is closed first, after asking.
CloseApplications=yes
RestartApplications=no

; One click: there is nothing to decide but the desktop icon, which is on the first page.
DisableWelcomePage=no
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes

WizardStyle=modern dynamic
WizardBackImageFile=light-100.png,light-150.png,light.png
WizardBackImageFileDynamicDark=dark-100.png,dark-150.png,dark.png
WizardBackColor=#fcebe2
WizardBackColorDynamicDark=#2b1c27
WizardImageFile=logo.png
WizardImageFileDynamicDark=logo.png
WizardSmallImageFile=logo-small.png
WizardSmallImageFileDynamicDark=logo-small.png

[Messages]
SetupAppTitle=MixPrep Setup
SetupWindowTitle=MixPrep Setup
WelcomeLabel1=Welcome to MixPrep
WelcomeLabel2=Names, groups and checks your stems, helps you set up a static mix, and exports it all ready for your DAW.%n%nIt takes a few seconds and needs no administrator.
FinishedHeadingLabel=MixPrep is ready
FinishedLabelNoIcons=Drop a folder of stems into its window to begin.
FinishedLabel=Drop a folder of stems into its window to begin. You find MixPrep in the Start menu.
ClickFinish=
ConfirmUninstall=Remove MixPrep from this computer?%n%nYour stems, your exports and your MixPrep settings stay where they are.

[Files]
Source: "{#Program}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\app\fonts\Nunito-OFL.txt"; DestDir: "{app}"; DestName: "Font licence.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\MixPrep"; Filename: "{app}\MixPrep.exe"; Comment: "Gets a folder of stems ready to mix"
Name: "{autodesktop}\MixPrep"; Filename: "{app}\MixPrep.exe"; Comment: "Gets a folder of stems ready to mix"; Check: WantsDesktopIcon

[Run]
Filename: "{app}\MixPrep.exe"; Description: "Open MixPrep"; Flags: nowait postinstall skipifsilent

[Code]
var
  Installed: String;            // the version that is there already
  DesktopIcon: TNewCheckBox;

function InitializeSetup: Boolean;
begin
  if not RegQueryStringValue(HKA, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#StringChange(SetupSetting("AppId"), "{{", "{")}_is1', 'DisplayVersion', Installed) then
    Installed := '';
  Result := True;
end;

procedure InitializeWizard;
begin
  with WizardForm do
  begin
    if Installed <> '' then
    begin
      WelcomeLabel1.Caption := 'Update MixPrep';
      if Installed = '{#Version}' then
        WelcomeLabel2.Caption := 'Version {#Version} is already here. This installs it again.'
      else
        WelcomeLabel2.Caption := 'This replaces version ' + Installed + ' with version {#Version}.';
      WelcomeLabel2.Caption := WelcomeLabel2.Caption + #13#10#13#10 + 'Your changes to songs, your colours and your reference tracks stay as they are.';
    end
    else
    begin
      DesktopIcon := TNewCheckBox.Create(WizardForm);
      DesktopIcon.Parent := WelcomePage;
      DesktopIcon.Caption := 'Put an icon on the desktop';
      DesktopIcon.Checked := True;
      DesktopIcon.Left := WelcomeLabel2.Left;
      DesktopIcon.Width := WelcomeLabel2.Width;
      DesktopIcon.Height := ScaleY(21);
      DesktopIcon.Top := WelcomeLabel2.Top + ScaleY(130);
      WelcomeLabel2.Height := ScaleY(122);
    end;
  end;
end;

{ An update leaves the desktop as it is. }
function WantsDesktopIcon: Boolean;
begin
  if Installed <> '' then
    Result := FileExists(ExpandConstant('{autodesktop}\MixPrep.lnk'))
  else
    Result := DesktopIcon.Checked;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpWelcome then
    if (Installed <> '') and (Installed <> '{#Version}') then
      WizardForm.NextButton.Caption := '&Update'
    else
      WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall);
end;

{ Windows can't remove a program that is open. The app creates this mutex when it starts. }
function InitializeUninstall: Boolean;
begin
  Result := True;
  while Result and CheckForMutexes('MixPrepIsOpen') do
    Result := SuppressibleMsgBox('MixPrep is open. Close it, then choose Retry.', mbInformation, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;
