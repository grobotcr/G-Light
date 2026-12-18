; Instalador de G-Light para Windows 10/11 (x64). Se instala en el usuario: no pide permisos de administrador.
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef SourceExe
  #define SourceExe "..\build\GLight_artefacts\Release\G-Light.exe"
#endif

[Setup]
AppId={{6C1E7A52-3F0B-4C8E-9A41-2B7D5E0C9F13}
AppName=G-Light
AppVersion={#AppVersion}
AppVerName=G-Light {#AppVersion}
AppPublisher=grobotcr
AppPublisherURL=https://github.com/grobotcr/G-Light
DefaultDirName={autopf}\G-Light
DefaultGroupName=G-Light
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=..\dist
OutputBaseFilename=G-Light-{#AppVersion}-Instalador
SetupIconFile=G-Light.ico
UninstallDisplayIcon={app}\G-Light.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; GroupDescription: "Accesos directos:"

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LEEME.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme
Source: "..\licencias\*"; DestDir: "{app}\licencias"; Flags: ignoreversion

[Icons]
Name: "{group}\G-Light"; Filename: "{app}\G-Light.exe"
Name: "{group}\Desinstalar G-Light"; Filename: "{uninstallexe}"
Name: "{autodesktop}\G-Light"; Filename: "{app}\G-Light.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\G-Light.exe"; Description: "Abrir G-Light"; Flags: nowait postinstall skipifsilent
