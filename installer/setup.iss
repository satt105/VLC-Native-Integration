#ifndef AppVersion
  #error AppVersion is not defined: build with tools/make-installer.ps1
#endif
#if !Defined(PluginX64) && !Defined(PluginX86) && !Defined(PluginArm64)
  #error No plugin DLL was given: build with tools/make-installer.ps1
#endif

#define AppName       "VLC Native Integration"
#define PluginFile    "libwinintegration_plugin.dll"
#define ModuleName    "winintegration"

[Setup]
AppId={{D97A1929-0B22-4B45-A5F2-108C2226D2A1}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Thomas Bouret (satt105)
AppCopyright=Copyright (C) 2026 Thomas Bouret (satt105)
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\{#AppName}
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
UsedUserAreasWarning=no
ArchitecturesAllowed=x86compatible x64compatible arm64
ArchitecturesInstallIn64BitMode=x64compatible arm64
MinVersion=10.0.14393
OutputDir=..\dist
OutputBaseFilename=vlc-native-integration-{#AppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=auto
CloseApplications=yes
RestartApplications=no
UninstallDisplayName={#AppName}
UninstallDisplayIcon={uninstallexe}
SetupLogging=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
french.VlcPageCaption=Emplacement de VLC
french.VlcPageDescription=Dans quel VLC faut-il installer l'intégration ?
french.VlcPageSubCaption=L'intégration sera ajoutée aux plugins du VLC ci-dessous. Pour en choisir un autre, cliquez sur Parcourir.
french.VlcNotFound=Aucun VLC n'a été trouvé dans ce dossier (vlc.exe est introuvable) :%n%1
french.VlcArchUnsupported=Ce VLC (%1) n'est pas pris en charge par cet installeur.
french.VlcRunning=VLC est ouvert. Fermez-le, puis cliquez sur OK pour continuer.
french.VlcStillRunning=VLC est toujours ouvert : fermez-le et relancez l'installation.
french.ReadyVlc=VLC :
french.ReadyEnable=L'intégration sera activée automatiquement dans VLC.
french.FinishedHint=Démarrez VLC : les touches multimédia du clavier, le panneau média de Windows et la barre des tâches le piloteront désormais.
french.RefreshingPlugins=Mise à jour de la liste des plugins de VLC...

english.VlcPageCaption=VLC location
english.VlcPageDescription=Which VLC should the integration be installed into?
english.VlcPageSubCaption=The integration will be added to the plugins of the VLC below. To pick another one, click Browse.
english.VlcNotFound=No VLC was found in this folder (vlc.exe is missing):%n%1
english.VlcArchUnsupported=This VLC (%1) is not supported by this installer.
english.VlcRunning=VLC is running. Close it, then click OK to continue.
english.VlcStillRunning=VLC is still running: close it and start the installation again.
english.ReadyVlc=VLC:
english.ReadyEnable=The integration will be enabled in VLC automatically.
english.FinishedHint=Start VLC: the keyboard media keys, the Windows media flyout and the taskbar now control it.
english.RefreshingPlugins=Refreshing VLC's plugin list...

[Files]
#ifdef PluginX64
Source: "{#PluginX64}"; DestDir: "{code:PluginDir}"; DestName: "{#PluginFile}"; Check: TargetIs('x64'); Flags: ignoreversion restartreplace uninsrestartdelete
#endif
#ifdef PluginX86
Source: "{#PluginX86}"; DestDir: "{code:PluginDir}"; DestName: "{#PluginFile}"; Check: TargetIs('x86'); Flags: ignoreversion restartreplace uninsrestartdelete
#endif
#ifdef PluginArm64
Source: "{#PluginArm64}"; DestDir: "{code:PluginDir}"; DestName: "{#PluginFile}"; Check: TargetIs('arm64'); Flags: ignoreversion restartreplace uninsrestartdelete
#endif
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[INI]
Filename: "{app}\install.ini"; Section: "Install"; Key: "VlcDir"; String: "{code:VlcDir}"
Filename: "{app}\install.ini"; Section: "Install"; Key: "Vlcrc"; String: "{code:VlcrcPath}"

[UninstallDelete]
Type: files; Name: "{app}\install.ini"

[Run]
Filename: "{code:VlcDir}\vlc-cache-gen.exe"; Parameters: """{code:VlcDir}\plugins"""; StatusMsg: "{cm:RefreshingPlugins}"; Flags: runhidden waituntilterminated skipifdoesntexist

[UninstallRun]
Filename: "{code:VlcDir}\vlc-cache-gen.exe"; Parameters: """{code:VlcDir}\plugins"""; Flags: runhidden waituntilterminated skipifdoesntexist; RunOnceId: "RefreshPlugins"

[Code]
const
  MachineX86 = $014C;
  MachineX64 = $8664;
  MachineArm64 = $AA64;

var
  VlcPage: TInputDirWizardPage;
  TargetArch: String;   // 'x64', 'x86' or 'arm64' once the VLC folder is validated

function VlcDir(Param: String): String;
begin
  Result := RemoveBackslashUnlessRoot(VlcPage.Values[0]);
end;

function PluginDir(Param: String): String;
begin
  Result := AddBackslash(VlcDir('')) + 'plugins\misc';
end;

function VlcrcPath(Param: String): String;
begin
  Result := ExpandConstant('{param:VLCRC|}');
  if Result = '' then
    Result := ExpandConstant('{userappdata}\vlc\vlcrc');
end;

function TargetIs(const Arch: String): Boolean;
begin
  Result := TargetArch = Arch;
end;

function IsArchIncluded(const Arch: String): Boolean;
begin
  Result := False;
#ifdef PluginX64
  if Arch = 'x64' then Result := True;
#endif
#ifdef PluginX86
  if Arch = 'x86' then Result := True;
#endif
#ifdef PluginArm64
  if Arch = 'arm64' then Result := True;
#endif
end;

function ReadPeMachine(const FileName: String): Integer;
var
  Data: AnsiString;
  Offset: Integer;
begin
  Result := 0;
  if not LoadStringFromFile(FileName, Data) then
    Exit;
  if (Length(Data) < $40) or (Data[1] <> 'M') or (Data[2] <> 'Z') then
    Exit;
  Offset := Ord(Data[$3D]) or (Ord(Data[$3E]) shl 8) or (Ord(Data[$3F]) shl 16) or (Ord(Data[$40]) shl 24);
  if (Offset <= 0) or (Length(Data) < Offset + 6) then
    Exit;
  if (Data[Offset + 1] <> 'P') or (Data[Offset + 2] <> 'E') or (Data[Offset + 3] <> #0) or (Data[Offset + 4] <> #0) then
    Exit;
  Result := Ord(Data[Offset + 5]) or (Ord(Data[Offset + 6]) shl 8);
end;

function ArchOfMachine(Machine: Integer): String;
begin
  case Machine of
    MachineX64:   Result := 'x64';
    MachineX86:   Result := 'x86';
    MachineArm64: Result := 'arm64';
  else
    Result := '';
  end;
end;

function DetectVlcDir: String;
begin
  Result := ExpandConstant('{param:VLCDIR|}');
  if Result <> '' then
    Exit;
  if IsWin64 and RegQueryStringValue(HKLM64, 'SOFTWARE\VideoLAN\VLC', 'InstallDir', Result)
     and FileExists(AddBackslash(Result) + 'vlc.exe') then
    Exit;
  if RegQueryStringValue(HKLM32, 'SOFTWARE\VideoLAN\VLC', 'InstallDir', Result)
     and FileExists(AddBackslash(Result) + 'vlc.exe') then
    Exit;
  Result := ExpandConstant('{autopf}\VideoLAN\VLC');
end;

function ValidateVlcDir: String;
var
  Exe, Arch: String;
begin
  Result := '';
  Exe := AddBackslash(VlcDir('')) + 'vlc.exe';
  if not FileExists(Exe) then
  begin
    Result := FmtMessage(CustomMessage('VlcNotFound'), [VlcDir('')]);
    Exit;
  end;

  Arch := ArchOfMachine(ReadPeMachine(Exe));
  if (Arch = '') or not IsArchIncluded(Arch) then
  begin
    if Arch = '' then
      Arch := '?';
    Result := FmtMessage(CustomMessage('VlcArchUnsupported'), [Arch]);
    Exit;
  end;
  TargetArch := Arch;
end;

function IsVlcRunning(const Dir: String): Boolean;
var
  Locator, Service, Processes, Process: Variant;
  I: Integer;
  Path: String;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Processes := Service.ExecQuery('SELECT ExecutablePath FROM Win32_Process WHERE Name = ''vlc.exe''');
    for I := 0 to Processes.Count - 1 do
    begin
      Process := Processes.ItemIndex(I);
      if not VarIsNull(Process.ExecutablePath) then
      begin
        Path := Process.ExecutablePath;
        if CompareText(RemoveBackslashUnlessRoot(ExtractFileDir(Path)), RemoveBackslashUnlessRoot(Dir)) = 0 then
        begin
          Result := True;
          Exit;
        end;
      end;
    end;
  except
  end;
end;

function WaitForVlcClosed(const Dir: String): Boolean;
begin
  Result := True;
  while IsVlcRunning(Dir) do
    if SuppressibleMsgBox(CustomMessage('VlcRunning'), mbInformation, MB_OKCANCEL, IDCANCEL) = IDCANCEL then
    begin
      Result := False;
      Exit;
    end;
end;

{ vlcrc is UTF-8, so it is edited as raw bytes and only the extraintf line changes. }
function StartsAt(const Data: AnsiString; Index: Integer; const Prefix: AnsiString): Boolean;
var
  I: Integer;
begin
  Result := Index + Length(Prefix) - 1 <= Length(Data);
  if not Result then
    Exit;
  for I := 1 to Length(Prefix) do
    if Data[Index + I - 1] <> Prefix[I] then
    begin
      Result := False;
      Exit;
    end;
end;

function FindLine(const Data, Key: AnsiString; var LineEnd: Integer): Integer;
var
  I: Integer;
begin
  Result := 0;
  I := 1;
  while I <= Length(Data) do
  begin
    if StartsAt(Data, I, Key) then
    begin
      Result := I;
      LineEnd := I;
      while (LineEnd <= Length(Data)) and (Data[LineEnd] <> #10) and (Data[LineEnd] <> #13) do
        LineEnd := LineEnd + 1;
      LineEnd := LineEnd - 1;
      Exit;
    end;
    while (I <= Length(Data)) and (Data[I] <> #10) do
      I := I + 1;
    I := I + 1;
  end;
end;

function EditModuleList(const Value: AnsiString; Enable: Boolean): AnsiString;
var
  Rest, Item: AnsiString;
  P: Integer;
begin
  Result := '';
  Rest := Value;
  while Rest <> '' do
  begin
    P := Pos(':', Rest);
    if P = 0 then
    begin
      Item := Rest;
      Rest := '';
    end
    else
    begin
      Item := Copy(Rest, 1, P - 1);
      Rest := Copy(Rest, P + 1, Length(Rest));
    end;
    Item := Trim(Item);
    if (Item <> '') and (Item <> '{#ModuleName}') then
    begin
      if Result <> '' then
        Result := Result + ':';
      Result := Result + Item;
    end;
  end;

  if Enable then
  begin
    if Result <> '' then
      Result := Result + ':';
    Result := Result + '{#ModuleName}';
  end;
end;

procedure SetModuleEnabled(const Path: String; Enable: Boolean);
var
  Data, Value, NewLine: AnsiString;
  Start, LineEnd: Integer;
begin
  if not LoadStringFromFile(Path, Data) then
  begin
    if Enable then
    begin
      ForceDirectories(ExtractFileDir(Path));
      SaveStringToFile(Path, '[core]' + #10 + 'extraintf={#ModuleName}' + #10, False);
    end;
    Exit;
  end;

  Value := '';
  Start := FindLine(Data, 'extraintf=', LineEnd);
  if Start > 0 then
    Value := Copy(Data, Start + 10, LineEnd - Start - 9)
  else
    Start := FindLine(Data, '#extraintf=', LineEnd);

  Value := EditModuleList(Value, Enable);
  if Value = '' then
    NewLine := '#extraintf='
  else
    NewLine := 'extraintf=' + Value;

  if Start > 0 then
    Data := Copy(Data, 1, Start - 1) + NewLine + Copy(Data, LineEnd + 1, Length(Data))
  else if not Enable then
    Exit
  else if FindLine(Data, '[core]', LineEnd) > 0 then
    Data := Copy(Data, 1, LineEnd) + #10 + NewLine + Copy(Data, LineEnd + 1, Length(Data))
  else
    Data := Data + #10 + '[core]' + #10 + NewLine + #10;

  if not SaveStringToFile(Path, Data, False) then
    Log('Could not write ' + Path);
end;

procedure InitializeWizard;
begin
  VlcPage := CreateInputDirPage(wpWelcome, CustomMessage('VlcPageCaption'), CustomMessage('VlcPageDescription'),
                                CustomMessage('VlcPageSubCaption'), False, '');
  VlcPage.Add('');
  VlcPage.Values[0] := DetectVlcDir;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Error: String;
begin
  Result := True;
  if CurPageID = VlcPage.ID then
  begin
    Error := ValidateVlcDir;
    if Error <> '' then
    begin
      SuppressibleMsgBox(Error, mbError, MB_OK, IDOK);
      Result := False;
    end;
  end;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := CustomMessage('ReadyVlc') + NewLine + Space + VlcDir('') + ' (' + TargetArch + ')' + NewLine + NewLine
          + CustomMessage('ReadyEnable');
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := ValidateVlcDir;
  if Result = '' then
    if not WaitForVlcClosed(VlcDir('')) then
      Result := CustomMessage('VlcStillRunning');
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    SetModuleEnabled(VlcrcPath(''), True);
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpFinished then
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + CustomMessage('FinishedHint');
end;

function InstalledSetting(const Key: String): String;
begin
  Result := GetIniString('Install', Key, '', ExpandConstant('{app}\install.ini'));
end;

function InitializeUninstall: Boolean;
begin
  Result := WaitForVlcClosed(InstalledSetting('VlcDir'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Vlcrc: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    Vlcrc := InstalledSetting('Vlcrc');
    if Vlcrc = '' then
      Vlcrc := ExpandConstant('{userappdata}\vlc\vlcrc');
    SetModuleEnabled(Vlcrc, False);
  end;
end;
