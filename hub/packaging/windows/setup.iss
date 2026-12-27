; CrossPDA Hub Setup.exe: a wrapper around the MSI that Gradle builds.
;
; The MSI stays the installed program (Settings > Apps lists it, and it
; uninstalls the app). This Setup.exe only adds what the MSI cannot do: when
; a copy is already installed, it asks whether to keep or remove the data in
; %APPDATA%\CrossPDA (backed up to Documents first), removes the old copy,
; and then runs the new MSI.
;
; In the code section, no line may start with # or [ : the preprocessor
; would read it as a directive or a section tag.
;
; Built by hub\package-windows.ps1 with Inno Setup 6:
;   ISCC.exe /DAppVersion=0.1.0 /DMsiPath=<path to the .msi> /O<output folder> setup.iss

#ifndef AppVersion
  #error Pass /DAppVersion=<hub.version>
#endif
#ifndef MsiPath
  #error Pass /DMsiPath=<path to the .msi>
#endif
#define MsiName ExtractFileName(MsiPath)

; upgradeUuid in hub/desktop/build.gradle.kts: the MSI's UpgradeCode, the
; same for every version.
#define UpgradeCode "{599a2950-e7c1-4965-8403-ee03e891df81}"

[Setup]
AppName=CrossPDA Hub
AppVersion={#AppVersion}
AppPublisher=CrossPDA
VersionInfoVersion={#AppVersion}
; Installs for the current user, like the MSI: no administrator rights.
PrivilegesRequired=lowest
; The MSI is the installed program; this Setup.exe leaves no uninstall entry.
Uninstallable=no
CreateAppDir=no
DisableWelcomePage=yes
DisableProgramGroupPage=yes
; With no copy installed, no page is shown and the MSI starts straight away.
; Otherwise Next on the data page reads "Install".
DisableReadyPage=yes
; Setup installs no files itself, so it has no files to close apps for.
CloseApplications=no
ArchitecturesAllowed=x64compatible
SetupIconFile=..\..\desktop\icons\icon.ico
WizardStyle=modern
OutputBaseFilename=CrossPDA Hub Setup
Compression=lzma2
SolidCompression=yes
; Log in %TEMP% (Setup Log <date>.txt), for problem reports.
SetupLogging=yes

[Files]
; Not installed: the code below extracts it to {tmp} and runs msiexec on it.
Source: "{#MsiPath}"; Flags: dontcopy nocompression

[Messages]
FinishedHeadingLabel=CrossPDA Hub is installed
FinishedLabelNoIcons=Setup has finished installing CrossPDA Hub on your computer.

[Code]
const
  ERROR_SUCCESS = 0;
  ERROR_INSTALL_USEREXIT = 1602;
  ERROR_UNKNOWN_PRODUCT = 1605;
  ERROR_SUCCESS_REBOOT_INITIATED = 1641;
  ERROR_SUCCESS_REBOOT_REQUIRED = 3010;
  ATTR_REPARSE_POINT = $400;  // FILE_ATTRIBUTE_REPARSE_POINT: a junction or symbolic link
  AppExe = 'CrossPDA Hub.exe';

type
  TInt64Array = array of Int64;

// Finding the installed copy: MsiEnumRelatedProducts asks Windows Installer
// itself for every product with our UpgradeCode, in every context this user
// can see (per user and per machine). The registry alternative means reading
// Installer\UpgradeCodes keys, whose GUIDs are stored in a scrambled
// ("packed") form, in different places for per-user and per-machine installs;
// that is undocumented and easy to get wrong.
function MsiEnumRelatedProducts(UpgradeCode: String; Reserved: DWORD; Index: DWORD; ProductBuf: String): Cardinal;
  external 'MsiEnumRelatedProductsW@msi.dll stdcall';
function MsiGetProductInfo(Product: String; Prop: String; ValueBuf: String; var BufLen: DWORD): Cardinal;
  external 'MsiGetProductInfoW@msi.dll stdcall';

var
  InstalledCodes: TArrayOfString;
  DataPage: TInputOptionWizardPage;
  BackupDir: String;
  // Every file copied to the backup: its path below the data folder and its size.
  BackupFiles: TArrayOfString;
  BackupSizes: TInt64Array;
  // Links (junctions, symbolic links) found in the data folder: not followed, not copied.
  SkippedLinks: String;
  RestartNeeded: Boolean;
  InstallNote: String;

// The same folder as HubService.kt: %APPDATA%\CrossPDA, from the APPDATA
// variable when it is set.
function DataDir: String;
begin
  Result := GetEnv('APPDATA');
  if Result = '' then
    Result := ExpandConstant('{userappdata}');
  Result := AddBackslash(Result) + 'CrossPDA';
end;

function FindInstalled(var Codes: TArrayOfString): Boolean;
var
  Index: DWORD;
  Buf: String;
begin
  SetArrayLength(Codes, 0);
  Index := 0;
  while True do begin
    // A product code is 38 characters; Windows writes a 39th, the final #0.
    Buf := StringOfChar(' ', 39);
    if MsiEnumRelatedProducts('{#UpgradeCode}', 0, Index, Buf) <> ERROR_SUCCESS then
      Break;  // ERROR_NO_MORE_ITEMS, or no Windows Installer data at all
    SetArrayLength(Codes, GetArrayLength(Codes) + 1);
    Codes[GetArrayLength(Codes) - 1] := Copy(Buf, 1, 38);
    Index := Index + 1;
  end;
  Result := GetArrayLength(Codes) > 0;
end;

function ProductVersion(Code: String): String;
var
  Buf: String;
  Len: DWORD;
begin
  Len := 64;
  Buf := StringOfChar(' ', Len);
  if MsiGetProductInfo(Code, 'VersionString', Buf, Len) = ERROR_SUCCESS then
    Result := Copy(Buf, 1, Len)
  else
    Result := '';
end;

function IsProcessRunning: Boolean;
var
  Locator, Service, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name = ''' + AppExe + '''');
    Result := Found.Count > 0;
  except
    Log('Process check failed: ' + GetExceptionMessage);
  end;
end;

// The app keeps hub.lock open while it runs (HubService.kt), so opening it
// with no sharing fails. This also catches a copy started under another name.
function IsStoreInUse: Boolean;
var
  Stream: TFileStream;
  LockFile: String;
begin
  Result := False;
  LockFile := DataDir + '\hub.lock';
  if not FileExists(LockFile) then
    Exit;
  try
    Stream := TFileStream.Create(LockFile, fmOpenReadWrite or fmShareExclusive);
    Stream.Free;
  except
    Result := True;
  end;
end;

// True when the app is closed; False when the user chose Cancel.
function WaitForAppClosed: Boolean;
begin
  Result := True;
  while IsProcessRunning or IsStoreInUse do begin
    if SuppressibleMsgBox('CrossPDA Hub is open. Please close its window, then click Retry.',
        mbError, MB_RETRYCANCEL, IDCANCEL) = IDCANCEL then begin
      Result := False;
      Exit;
    end;
  end;
end;

procedure InitializeWizard;
var
  Version: String;
begin
  if not FindInstalled(InstalledCodes) then
    Exit;
  Version := ProductVersion(InstalledCodes[0]);
  if Version <> '' then
    Version := ' ' + Version;
  DataPage := CreateInputOptionPage(wpWelcome,
    'CrossPDA Hub' + Version + ' is already installed',
    'Setup will remove it and install CrossPDA Hub {#AppVersion}.',
    'What should happen to your data on this PC?' + #13#10#13#10 +
    'Keep my data: your notes, tasks, contacts, calendar, device pairings and settings stay on this PC, and the new version uses them.' + #13#10#13#10 +
    'Remove my data too: deletes this PC''s copy of your notes, tasks, contacts, calendar, device pairings and settings (the folder ' + DataDir + '). ' +
    'Before it changes anything, Setup saves a copy of that folder in your Documents folder. ' +
    'Your CrossPDA device keeps its own copy and is not changed.',
    True, False);
  DataPage.Add('Keep my data');
  DataPage.Add('Remove my data too');
  DataPage.Values[0] := True;
end;

function RemoveData: Boolean;
begin
  Result := (DataPage <> nil) and DataPage.Values[1];
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (DataPage <> nil) and (CurPageID = DataPage.ID) and RemoveData then
    Result := SuppressibleMsgBox(
      'This deletes this PC''s copy of your notes, tasks, contacts, calendar, device pairings and settings.' + #13#10#13#10 +
      'A backup is saved in your Documents folder first. Your device keeps its own copy.' + #13#10#13#10 +
      'Remove your data?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
end;

function RunMsiexec(Params: String; var Code: Integer): Boolean;
begin
  Log('msiexec ' + Params);
  Result := Exec(ExpandConstant('{sys}\msiexec.exe'), Params, '', SW_SHOW, ewWaitUntilTerminated, Code);
  Log(Format('msiexec exit code %d', [Code]));
end;

function IsMsiSuccess(Code: Integer): Boolean;
begin
  Result := (Code = ERROR_SUCCESS) or (Code = ERROR_SUCCESS_REBOOT_REQUIRED) or (Code = ERROR_SUCCESS_REBOOT_INITIATED);
end;

function JoinPath(Dir, Name: String): String;
begin
  if Dir = '' then
    Result := Name
  else
    Result := Dir + '\' + Name;
end;

// Copies the folder Rel below SrcRoot to the same place below DstRoot, and
// records each copied file's path and size. Links are recorded in
// SkippedLinks and not followed. A folder that cannot be listed is an error:
// a real folder always lists "." and "..".
function CopyTree(SrcRoot, DstRoot, Rel: String; var Error: String): Boolean;
var
  Rec: TFindRec;
  Src, Dst, Item: String;
  N: Integer;
begin
  Src := JoinPath(SrcRoot, Rel);
  Dst := JoinPath(DstRoot, Rel);
  Result := ForceDirectories(Dst);
  if not Result then begin
    Error := 'Could not create the folder ' + Dst + '.';
    Exit;
  end;
  if not FindFirst(Src + '\*', Rec) then begin
    Error := 'Could not read the folder ' + Src + '.';
    Result := False;
    Exit;
  end;
  try
    repeat
      if (Rec.Name <> '.') and (Rec.Name <> '..') then begin
        Item := JoinPath(Rel, Rec.Name);
        if (Rec.Attributes and ATTR_REPARSE_POINT) <> 0 then begin
          Log('Not copied (a link): ' + Item);
          SkippedLinks := SkippedLinks + #13#10 + Item;
        end else if (Rec.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0 then
          Result := CopyTree(SrcRoot, DstRoot, Item, Error)
        else begin
          Result := CopyFile(JoinPath(SrcRoot, Item), JoinPath(DstRoot, Item), True);
          if Result then begin
            N := GetArrayLength(BackupFiles);
            SetArrayLength(BackupFiles, N + 1);
            SetArrayLength(BackupSizes, N + 1);
            BackupFiles[N] := Item;
            BackupSizes[N] := Int64(Rec.SizeHigh) * 4294967296 + Int64(Rec.SizeLow);
          end else
            Error := 'Could not copy ' + JoinPath(SrcRoot, Item) + '.';
        end;
      end;
    until (not Result) or (not FindNext(Rec));
  finally
    FindClose(Rec);
  end;
end;

// Checks each recorded file in the backup, by its own path: it must exist and
// have the size the original had.
function VerifyBackup(var Error: String): Boolean;
var
  I: Integer;
  Size: Int64;
begin
  Result := True;
  for I := 0 to GetArrayLength(BackupFiles) - 1 do begin
    if not FileSize64(JoinPath(BackupDir, BackupFiles[I]), Size) then begin
      Error := 'The backup copy of ' + BackupFiles[I] + ' is missing or cannot be read.';
      Result := False;
      Exit;
    end;
    if Size <> BackupSizes[I] then begin
      Error := 'The backup copy of ' + BackupFiles[I] + ' has ' + IntToStr(Size) + ' bytes; the original has ' +
        IntToStr(BackupSizes[I]) + '.';
      Result := False;
      Exit;
    end;
  end;
end;

// A new folder in Documents, e.g. "CrossPDA backup 2026-12-27 2015".
function NewBackupDir: String;
var
  Base: String;
  N: Integer;
begin
  Base := ExpandConstant('{userdocs}\CrossPDA backup ') + GetDateTimeString('yyyy-mm-dd hhnn', '-', ':');
  Result := Base;
  N := 2;
  while DirExists(Result) or FileExists(Result) do begin
    Result := Format('%s (%d)', [Base, N]);
    N := N + 1;
  end;
end;

// Copies the data folder to a new backup folder and checks the copy. Returns
// an error message, or '' when the backup is complete. Changes nothing else.
function BackUpData: String;
var
  Error: String;
begin
  Result := '';
  BackupDir := NewBackupDir;
  Log('Backing up ' + DataDir + ' to ' + BackupDir);
  Error := '';
  if CopyTree(DataDir, BackupDir, '', Error) then
    VerifyBackup(Error);
  if Error <> '' then begin
    Log('Backup failed: ' + Error);
    // Only the half-made backup, a folder Setup created a moment ago.
    DelTree(BackupDir, True, True, True);
    BackupDir := '';
    Result := 'Setup could not back up your data, so it stopped. Nothing was changed: CrossPDA Hub and your data are as they were.' + #13#10#13#10 +
      Error + #13#10#13#10 +
      'Free some space in your Documents folder and run Setup again, or choose Keep my data.';
    Exit;
  end;
  Log('Backup complete: ' + IntToStr(GetArrayLength(BackupFiles)) + ' files');
end;

// DelTree does not follow junctions or symbolic links: it lists a folder
// only if it is not a reparse point, and otherwise removes just the link
// (Projects/Src/Setup.InstFunc.pas, function DelTree, in Inno Setup 6.7.4).
function DeleteData: String;
begin
  Result := '';
  if not DelTree(DataDir, True, True, True) or DirExists(DataDir) then
    Result := 'The old version of CrossPDA Hub was removed, but some of your data could not be deleted from ' + DataDir + '.' + #13#10#13#10 +
      'A full backup is in ' + BackupDir + '. Close any program using that folder, delete the folder yourself, then run Setup again.';
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Progress: TOutputProgressWizardPage;
  Codes: TArrayOfString;
  I, Code: Integer;
  Msi, UninstallLog, BackupNote: String;
begin
  Result := '';
  // Start clean each time: after an error the user can go Back and choose again.
  BackupDir := '';
  SetArrayLength(BackupFiles, 0);
  SetArrayLength(BackupSizes, 0);
  SkippedLinks := '';
  UninstallLog := ExpandConstant('{%TEMP}\CrossPDA Hub uninstall.log');
  Progress := CreateOutputProgressPage('Installing CrossPDA Hub', '');
  Progress.Show;
  try
    if GetArrayLength(InstalledCodes) > 0 then begin
      // 1. The app must not be running: it holds the data folder open.
      Progress.SetText('Checking that CrossPDA Hub is closed...', '');
      if not WaitForAppClosed then begin
        Result := 'Setup was cancelled. Nothing was changed.';
        Exit;
      end;

      // 2. Remove only: back up and check the copy while the PC is unchanged.
      if RemoveData and DirExists(DataDir) then begin
        Progress.SetText('Backing up your data...', DataDir);
        Result := BackUpData;
        if Result <> '' then
          Exit;
      end;
      if BackupDir <> '' then
        BackupNote := ' A backup made just now is in ' + BackupDir + '; you can delete it.'
      else
        BackupNote := '';

      // 3. Remove the old copy, quietly. A failure stops Setup with the data untouched.
      for I := 0 to GetArrayLength(InstalledCodes) - 1 do begin
        Progress.SetText('Removing the old version of CrossPDA Hub...', InstalledCodes[I]);
        if not RunMsiexec('/x ' + InstalledCodes[I] + ' /qn /norestart /l*v "' + UninstallLog + '"', Code) then begin
          Result := 'Could not start Windows Installer to remove the old version: ' + SysErrorMessage(Code) +
            '. Your data was not touched.' + BackupNote;
          Exit;
        end;
        if not IsMsiSuccess(Code) and (Code <> ERROR_UNKNOWN_PRODUCT) then begin
          Result := 'Removing the old version of CrossPDA Hub failed (Windows Installer error ' + IntToStr(Code) + '). ' +
            'Your data was not touched.' + BackupNote + #13#10#13#10 + 'Details are in ' + UninstallLog +
            '. You can also remove CrossPDA Hub in Settings > Apps, then run Setup again.';
          Exit;
        end;
        if (Code = ERROR_SUCCESS_REBOOT_REQUIRED) or (Code = ERROR_SUCCESS_REBOOT_INITIATED) then
          RestartNeeded := True;
      end;
      if FindInstalled(Codes) then begin
        Result := 'The old version of CrossPDA Hub is still installed, so Setup stopped. Your data was not touched.' + BackupNote + #13#10#13#10 +
          'Remove CrossPDA Hub in Settings > Apps, then run Setup again.';
        Exit;
      end;

      // 4. Remove only: delete the data folder, now that the backup is checked.
      if RemoveData and (BackupDir <> '') then begin
        Progress.SetText('Removing your data...', DataDir);
        Result := DeleteData;
        if Result <> '' then
          Exit;
      end;
    end;

    // 5. Install the new version with the MSI's own wizard, so the user can
    //    still choose the folder (dirChooser in build.gradle.kts) and sees
    //    Windows Installer's own messages.
    Progress.SetText('The CrossPDA Hub installer is open. Follow its steps to finish.', '');
    ExtractTemporaryFile('{#MsiName}');
    Msi := ExpandConstant('{tmp}\{#MsiName}');
    if not RunMsiexec('/i "' + Msi + '"', Code) then
      Result := 'Could not start Windows Installer: ' + SysErrorMessage(Code) + '.'
    else if Code = ERROR_INSTALL_USEREXIT then
      Result := 'The installation was cancelled, so CrossPDA Hub is not installed now.'
    else if not IsMsiSuccess(Code) then
      Result := 'Installing CrossPDA Hub failed (Windows Installer error ' + IntToStr(Code) + ').'
    else if Code <> ERROR_SUCCESS then
      RestartNeeded := True;
    if (Result <> '') and (GetArrayLength(InstalledCodes) > 0) then begin
      Result := Result + ' The old version was already removed.';
      if BackupDir <> '' then
        Result := Result + ' Your data was backed up to ' + BackupDir + ' and then removed.'
      else
        Result := Result + ' Your data is still in ' + DataDir + '.';
      Result := Result + #13#10#13#10 + 'Run Setup again to install CrossPDA Hub.';
    end;
    if (Result = '') and (BackupDir <> '') then begin
      InstallNote := 'Your old data was removed. A backup is in:' + #13#10 + BackupDir + #13#10#13#10 +
        'It holds this PC''s organiser data (notes, tasks, contacts, calendar) and its device pairings. ' +
        'Delete it once you no longer need it.';
      if SkippedLinks <> '' then
        InstallNote := InstallNote + #13#10#13#10 + 'These links were not copied or followed:' + SkippedLinks;
    end;
  finally
    Progress.Hide;
  end;
end;

// Windows Installer asked for a restart (3010). Inno uses PrepareToInstall's
// NeedsRestart only when Setup stops there, so it is reported here instead.
function NeedRestart: Boolean;
begin
  Result := RestartNeeded;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (InstallNote <> '') then
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + InstallNote;
end;
