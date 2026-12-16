; Instalador grafico oficial de ChazarIDE para Windows (Inno Setup 6)
; Compilado automaticamente por GitHub Actions (.github/workflows/release.yml)

#define MyAppName "ChazarIDE"
#ifndef MyAppVersion
  #define MyAppVersion "0.1.0-beta"
#endif
#define MyAppPublisher "AB Software Group"
#define MyAppURL "https://github.com/AngelMoralesChazari/ChazarIDE"
#define MyAppExeName "ChazarIDE.exe"

[Setup]
AppId={{C4A2A1DE-01B0-4E9A-8F3C-7D1E5A9B0001}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={localappdata}\Programs\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=ChazarIDE-{#MyAppVersion}-Setup
SetupIconFile=chazaride.ico
UninstallDisplayIcon={app}\chazaride.ico
WizardStyle=modern
WizardImageFile=wizard-sidebar.bmp
WizardSmallImageFile=wizard-small.bmp
ShowLanguageDialog=yes
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ChangesAssociations=yes

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
spanish.WelcomeLabel1=Bienvenido al instalador de ChazarIDE {#MyAppVersion}
spanish.WelcomeLabel2=Este asistente instalara ChazarIDE (AB Software Group) en tu equipo.%n%nChazarIDE es un entorno de desarrollo ligero en C++/Qt6 con analisis lexico, sintactico y semantico para Python, terminal interactiva y ejecucion multi-lenguaje.

[Tasks]
Name: "desktopicon"; Description: "Crear acceso directo en el Escritorio"; GroupDescription: "Accesos directos:"

[Files]
Source: "..\..\build\package\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "chazaride.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\ChazarIDE"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\chazaride.ico"
Name: "{group}\Desinstalar ChazarIDE"; Filename: "{uninstallexe}"
Name: "{autodesktop}\ChazarIDE"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\chazaride.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Ejecutar ChazarIDE ahora"; Flags: nowait postinstall skipifsilent
