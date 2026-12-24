; Instalador de Vizziuz Launcher (Inno Setup 6).
; 1) Ejecuta empaquetar.bat   2) Abre este archivo en Inno Setup y pulsa F9
; El instalador sale en %USERPROFILE%\VizziuzInstalador (fuera de OneDrive).

#define Origen GetEnv("LOCALAPPDATA") + "\VizziuzBuild\paquete\VizziuzLauncher"
#if !FileExists(Origen + "\VizziuzLauncher.exe")
  #error Falta el paquete. Ejecuta empaquetar.bat y vuelve a compilar.
#endif

#define ArchivoVersion FileOpen(SourcePath + "..\version.txt")
#define Version Trim(FileRead(ArchivoVersion))
#expr FileClose(ArchivoVersion)

[Setup]
AppId={{7C1E5B2A-9D43-4F6E-A8B1-3E2D90C4F517}
AppName=Vizziuz Launcher
AppVersion={#Version}
AppPublisher=Ovejoide
AppPublisherURL=https://github.com/Ovejoide/Vizziuz-Launcher
; Sin administrador y en la carpeta del usuario: el launcher guarda juegos,
; partidas y datos junto al programa y en Archivos de programa no podria.
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\Vizziuz Launcher
DefaultGroupName=Vizziuz Launcher
DisableProgramGroupPage=yes
MinVersion=10.0
#if Ver >= EncodeVer(6,3,0)
ArchitecturesAllowed=x64compatible
#endif
SetupIconFile={#SourcePath}..\logo\Vizziuz_Launcher_Logo.ico
UninstallDisplayIcon={app}\VizziuzLauncher.exe
OutputDir={#GetEnv("USERPROFILE")}\VizziuzInstalador
OutputBaseFilename=VizziuzLauncher-{#Version}-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
es.Nucleos=Descargar los núcleos de emulación (necesita internet)
en.Nucleos=Download the emulation cores (needs internet)

[Tasks]
Name: "escritorio"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#Origen}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Vizziuz Launcher"; Filename: "{app}\VizziuzLauncher.exe"; WorkingDir: "{app}"
Name: "{userdesktop}\Vizziuz Launcher"; Filename: "{app}\VizziuzLauncher.exe"; WorkingDir: "{app}"; Tasks: escritorio

[Run]
Filename: "{app}\descargar_nucleos.bat"; Description: "{cm:Nucleos}"; Flags: postinstall shellexec waituntilterminated skipifsilent
Filename: "{app}\VizziuzLauncher.exe"; Description: "{cm:LaunchProgram,Vizziuz Launcher}"; Flags: postinstall nowait skipifsilent
