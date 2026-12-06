; bibian Windows 설치기 (Inno Setup 6)
;   iscc /DAppVersion=0.0.1 [/DBbncExe=<bbnc-windows-x64.exe 경로>] packaging\windows\bibian.iss
; 결과: packaging\windows\Output\bibian-setup-<버전>.exe
;
; 관리자 권한 없이 사용자 폴더에 설치한다. 파일 복사와 .bbn 연결, 시작 메뉴는 이 설치기가 하고,
; 사용자 PATH와 C 컴파일러 확인·설치, 동작 확인은 'bbnc setup --installer'가 한다
; (CLI 설치와 같은 코드를 쓰기 위해).

#ifndef AppVersion
  #error Pass the version: iscc /DAppVersion=x.y.z bibian.iss
#endif
#ifndef BbncExe
  #define BbncExe "..\..\out\bbnc-windows-x64.exe"
#endif

[Setup]
AppId={{6B1E2F4A-3C5D-4E8F-9A0B-B1B1A2C3D4E5}
AppName=bibian
AppVersion={#AppVersion}
AppPublisher=bibian
DefaultDirName={localappdata}\Programs\bibian
DisableDirPage=auto
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ChangesAssociations=yes
ChangesEnvironment=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=bibian-setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\bin\bbnc.exe

[Tasks]
Name: "installcc"; Description: "Install a C compiler if missing"

[Files]
Source: "{#BbncExe}"; DestDir: "{app}\bin"; DestName: "bbnc.exe"; Flags: ignoreversion
Source: "bibian-terminal.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
Root: HKCU; Subkey: "Software\Classes\.bbn"; ValueType: string; ValueName: ""; ValueData: "bibian.file"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\bibian.file"; ValueType: string; ValueName: ""; ValueData: "bibian program"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\bibian.file\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\bbnc.exe"",0"
Root: HKCU; Subkey: "Software\Classes\bibian.file\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\bbnc.exe"" run --pause ""%1"""

[Icons]
Name: "{userprograms}\bibian terminal"; Filename: "powershell.exe"; Parameters: "-NoExit -ExecutionPolicy Bypass -File ""{app}\bibian-terminal.ps1"""; WorkingDir: "{userdocs}"; Comment: "PowerShell with bbnc ready"

[Run]
; 체크박스가 켜져 있으면 -y로 묻지 않고 C 컴파일러(MSYS2 UCRT64 gcc)까지 설치한다 (진행이 보이도록 창을 띄운다).
; 꺼져 있으면 컴파일러는 건드리지 않고 아무것도 묻지 않으므로 창을 숨긴다. PATH 변경은 --installer가 묻지 않고 한다.
Filename: "{app}\bin\bbnc.exe"; Parameters: "setup --installer -y --prefix ""{app}"""; StatusMsg: "Setting up bibian (PATH, C compiler)..."; Tasks: installcc; Flags: waituntilterminated
Filename: "{app}\bin\bbnc.exe"; Parameters: "setup --installer --no-install-cc --prefix ""{app}"""; StatusMsg: "Setting up bibian (PATH)..."; Tasks: not installcc; Flags: waituntilterminated runhidden

[UninstallRun]
Filename: "{app}\bin\bbnc.exe"; Parameters: "uninstall --installer -y --prefix ""{app}"""; RunOnceId: "bibian-unsetup"; Flags: waituntilterminated runhidden
