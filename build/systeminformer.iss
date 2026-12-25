; Build with Inno Setup 6.7.3. Payload is prepared by package_inno.ps1.
#if (Ver >> 8) != (EncodeVer(6, 7, 3) >> 8)
  #error This installer must be built with Inno Setup 6.7.3.
#endif
#ifndef BuildVersion
  #define BuildVersion "1.7.2"
#endif
#ifndef PayloadDir
  #define PayloadDir SourcePath + "output\inno-stage"
#endif
#ifndef PackageName
  #define PackageName "SystemInformer-zh " + BuildVersion
#endif
#ifndef PayloadDictionaryKiB
  #define PayloadDictionaryKiB 65536
#endif

#define ProductId "SystemInformer-zh-CN-Inno"

[Setup]
; Keep the existing internal identity so earlier Inno packages can be upgraded.
AppId={code:GetInstallationId}
AppName=SystemInformer
AppVersion={#BuildVersion}
AppVerName=SystemInformer {#BuildVersion}
AppPublisher=SystemInformer contributors
DefaultDirName={autopf}\SystemInformer
DefaultGroupName=SystemInformer
DisableDirPage=no
DisableProgramGroupPage=no
DirExistsWarning=no
AllowNoIcons=yes
UsePreviousAppDir=yes
UsePreviousGroup=yes
UsePreviousTasks=yes
UsePreviousLanguage=no
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
PrivilegesRequired=admin
WizardStyle=modern
SetupIconFile=..\SystemInformer\SystemInformer.ico
UninstallDisplayIcon={app}\SystemInformer.exe
UninstallDisplayName=SystemInformer
OutputDir=output
OutputBaseFilename={#PackageName}
VersionInfoVersion={#BuildVersion}.0
VersionInfoDescription=SystemInformer 安装程序
Compression=lzma2/ultra64
LZMADictionarySize={#PayloadDictionaryKiB}
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
ChangesAssociations=no
Uninstallable=yes
CreateUninstallRegKey=not IsIsolatedTest
UninstallLogMode=append

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加任务："; Check: not IsIsolatedTest
Name: "desktopicon\user"; Description: "仅当前用户"; Flags: exclusive; Check: not IsIsolatedTest
Name: "desktopicon\common"; Description: "所有用户"; Flags: exclusive unchecked; Check: not IsIsolatedTest

[Files]
; The staging directory is created from an explicit allowlist, never from a live installation.
; 按类型和文件名相邻压缩，让两种架构的同名组件共享匹配窗口
Source: "{#PayloadDir}\*"; DestDir: "{app}"; Flags: ignoreversion restartreplace recursesubdirs createallsubdirs sortfilesbyextension sortfilesbyname

[Icons]
Name: "{group}\SystemInformer"; Filename: "{app}\SystemInformer.exe"; WorkingDir: "{app}"; Check: not IsIsolatedTest
Name: "{group}\PE 查看器"; Filename: "{app}\peview.exe"; WorkingDir: "{app}"; Check: not IsIsolatedTest
Name: "{group}\卸载 SystemInformer"; Filename: "{uninstallexe}"; Check: not IsIsolatedTest
Name: "{commondesktop}\SystemInformer"; Filename: "{app}\SystemInformer.exe"; WorkingDir: "{app}"; Tasks: desktopicon\common; Check: not IsIsolatedTest

[InstallDelete]
; Remove the upstream updater left by earlier local packages
Type: files; Name: "{app}\plugins\Updater.dll"; Check: not IsIsolatedTest
Type: files; Name: "{app}\x86\plugins\Updater.dll"; Check: not IsIsolatedTest
; Remove only the shortcuts created by the previous package naming scheme.
Type: files; Name: "{autoprograms}\System Informer zh-CN\System Informer.lnk"; Check: not IsIsolatedTest
Type: files; Name: "{autoprograms}\System Informer zh-CN\PE Viewer.lnk"; Check: not IsIsolatedTest
Type: dirifempty; Name: "{autoprograms}\System Informer zh-CN"; Check: not IsIsolatedTest
Type: files; Name: "{autodesktop}\System Informer zh-CN.lnk"; Check: not IsIsolatedTest
Type: files; Name: "{autoprograms}\SystemInformer\PE Viewer.lnk"; Check: not IsIsolatedTest
; Remove the previous scope when the desktop shortcut selection changes
Type: files; Name: "{commondesktop}\SystemInformer.lnk"; Check: ShouldRemoveCommonDesktopShortcut

[Run]
Filename: "{app}\SystemInformer.exe"; Description: "立即启动 SystemInformer"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent runasoriginaluser; Check: not IsIsolatedTest

[Code]
function IsIsolatedTest: Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/ISOLATEDTEST') = 0 then
      Result := True;
end;

// The elevated account may differ from the user of this desktop.
function GetShellWindow: HWND;
  external 'GetShellWindow@user32.dll stdcall';
function GetWindowThreadProcessId(Window: HWND; var ProcessId: Cardinal): Cardinal;
  external 'GetWindowThreadProcessId@user32.dll stdcall';
function OpenProcess(Access: Cardinal; Inherit: BOOL; ProcessId: Cardinal): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function OpenProcessToken(Process: THandle; Access: Cardinal; var Token: THandle): BOOL;
  external 'OpenProcessToken@advapi32.dll stdcall';
function CloseHandle(Handle: THandle): BOOL;
  external 'CloseHandle@kernel32.dll stdcall';
function ImpersonateLoggedOnUser(Token: THandle): BOOL;
  external 'ImpersonateLoggedOnUser@advapi32.dll stdcall';
function RevertToSelf: BOOL;
  external 'RevertToSelf@advapi32.dll stdcall';
function SHGetFolderPath(Window: HWND; Folder: Integer; Token: THandle; Flags: Cardinal; Path: String): Integer;
  external 'SHGetFolderPathW@shell32.dll stdcall';

const
  PROCESS_QUERY_LIMITED_INFORMATION = $1000;
  TOKEN_DUPLICATE = $0002;
  TOKEN_QUERY = $0008;
  CSIDL_DESKTOPDIRECTORY = $0010;

function UpdateUserShortcut(CreateIcon: Boolean): Boolean;
var
  ProcessId: Cardinal;
  ShellProcess, Token: THandle;
  Desktop, Link, Target: String;
  Shell, Shortcut: Variant;
begin
  Result := False;
  if GetWindowThreadProcessId(GetShellWindow, ProcessId) = 0 then Exit;
  ShellProcess := OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, ProcessId);
  if ShellProcess = 0 then Exit;
  try
    if not OpenProcessToken(ShellProcess, TOKEN_QUERY or TOKEN_DUPLICATE, Token) then Exit;
  finally
    CloseHandle(ShellProcess);
  end;

  try
    if not ImpersonateLoggedOnUser(Token) then Exit;
    try
      SetLength(Desktop, 260);
      if SHGetFolderPath(0, CSIDL_DESKTOPDIRECTORY, Token, 0, Desktop) <> 0 then Exit;
      Desktop := Copy(Desktop, 1, Pos(#0, Desktop) - 1);
      if Desktop = '' then Exit;
      Link := AddBackslash(Desktop) + 'SystemInformer.lnk';
      Target := ExpandConstant('{app}\SystemInformer.exe');
      try
        if FileExists(Link) then
        begin
          Shell := CreateOleObject('WScript.Shell');
          Shortcut := Shell.CreateShortcut(Link);
          if (CompareText(Shortcut.TargetPath, Target) <> 0) or (Shortcut.Arguments <> '') then
          begin
            Log('保留同名的其他桌面快捷方式。');
            Result := not CreateIcon;
            Exit;
          end;
          if not CreateIcon then
          begin
            Result := DeleteFile(Link);
            Exit;
          end;
        end;
        if CreateIcon then
          CreateShellLink(Link, '', Target, '', ExpandConstant('{app}'), '', 0, SW_SHOWNORMAL);
        Result := True;
      except
        Log(GetExceptionMessage);
      end;
    finally
      if not RevertToSelf then RaiseException('无法恢复安装程序的用户身份。');
    end;
  finally
    CloseHandle(Token);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  CreateIcon: Boolean;
begin
  if (CurStep <> ssPostInstall) or IsIsolatedTest then Exit;
  CreateIcon := WizardIsTaskSelected('desktopicon\user');
  if not UpdateUserShortcut(CreateIcon) then
  begin
    Log('无法更新交互用户的桌面快捷方式。');
    if CreateIcon and not WizardSilent then
      SuppressibleMsgBox('程序已安装，但无法在当前用户桌面创建快捷方式。', mbInformation, MB_OK, IDOK);
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  InstallDir: String;
begin
  // Isolated installs never register an uninstall key.
  if (CurUninstallStep = usUninstall) and not IsIsolatedTest and
     RegQueryStringValue(HKLM, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#ProductId}_is1',
       'Inno Setup: App Path', InstallDir) and
     (CompareText(InstallDir, ExpandConstant('{app}')) = 0) then
    if not UpdateUserShortcut(False) then
      Log('无法清理交互用户的桌面快捷方式。');
end;

function ShouldRemoveCommonDesktopShortcut: Boolean;
begin
  Result := not IsIsolatedTest and not WizardIsTaskSelected('desktopicon\common');
end;

function GetInstallationId(Param: String): String;
begin
  if IsIsolatedTest then
    Result := 'SystemInformer-IsolatedRegression'
  else
    Result := '{#ProductId}';
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if IsIsolatedTest then
  begin
    if ExpandConstant('{param:DIR|}') = '' then
      Result := '隔离测试必须通过 /DIR 指定独立目录。'
    else if FileExists(ExpandConstant('{app}\SystemInformer.exe')) or
      FileExists(ExpandConstant('{app}\unins000.dat')) then
      Result := '隔离测试目录已有安装文件，请选择新的空目录。';
  end;
end;
