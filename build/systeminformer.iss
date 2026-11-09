; Build with Inno Setup 6.7.3. Payload is prepared by package_inno.ps1.
#if (Ver >> 8) != (EncodeVer(6, 7, 3) >> 8)
  #error This installer must be built with Inno Setup 6.7.3.
#endif
#ifndef BuildVersion
  #define BuildVersion "1.5.13"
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
Name: "{userdesktop}\SystemInformer"; Filename: "{app}\SystemInformer.exe"; WorkingDir: "{app}"; Tasks: desktopicon\user; Check: not IsIsolatedTest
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
Type: files; Name: "{userdesktop}\SystemInformer.lnk"; Check: ShouldRemoveUserDesktopShortcut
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

function ShouldRemoveUserDesktopShortcut: Boolean;
begin
  Result := not IsIsolatedTest and not WizardIsTaskSelected('desktopicon\user');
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
    Result := 'SystemInformer-zh-CN-Inno';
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
