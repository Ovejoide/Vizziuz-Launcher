; Instalador de Vizziuz Launcher (Inno Setup 6).
; El numero de version sale de version.txt: aqui no hay que cambiarlo.
; Lo normal es ejecutar empaquetar.bat: compila, llama a este archivo y deja el
; instalador en la carpeta VizziuzInstalador del proyecto.
; Tambien se puede abrir en Inno Setup y pulsar F9, despues de empaquetar.bat;
; asi sale en %USERPROFILE%\VizziuzInstalador (fuera de OneDrive).

#ifndef Salida
  #define Salida GetEnv("USERPROFILE") + "\VizziuzInstalador"
#endif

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
AppVerName=Vizziuz Launcher {#Version}
VersionInfoVersion={#Version}
VersionInfoProductVersion={#Version}
VersionInfoDescription=Instalador de Vizziuz Launcher
AppPublisher=Ovejoide
AppPublisherURL=https://github.com/Ovejoide/Vizziuz-Launcher
AppUpdatesURL=https://github.com/Ovejoide/Vizziuz-Launcher/releases/latest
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
OutputDir={#Salida}
OutputBaseFilename=VizziuzLauncher-{#Version}-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; Al actualizar, pide cerrar el launcher si esta abierto. Juegos, partidas y datos no se tocan.
CloseApplications=yes
RestartApplications=no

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
