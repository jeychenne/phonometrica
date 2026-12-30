; packaging/windows/build_installer.ps1 gives the version and the two folders on the command line of the compiler (/D). The
; values below are used when the script is compiled from Inno Setup itself.
#ifndef MyAppVersion
  #define MyAppVersion     "1.2.0"
#endif
#ifndef SourceRoot
  #define SourceRoot       "C:\Users\Julien\CLionProjects\phonometrica"
#endif
#ifndef BuildDir
  #define BuildDir         "C:\Devel\phon-deploy"
#endif

#define MyAppName          "Phonometrica"
#define MyAppPublisher     "Julien Eychenne & Léa Courdès-Murphy"
#define MyAppURL           "https://www.phonometrica-ling.org"
#define MyAppExeName       "phonometrica.exe"

[Setup]
AppId={{BCFF6817-CA0C-4A62-890F-BB2BFA35E2D3}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DisableDirPage=no
UsePreviousAppDir=yes
DisableProgramGroupPage=yes
LicenseFile={#SourceRoot}\LICENSE
OutputBaseFilename=setup_phonometrica
Compression=lzma2/ultra64
SolidCompression=yes
OutputDir={#SourceRoot}\packaging\windows
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
SetupIconFile={#SourceRoot}\icons\phonometrica.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
; build_installer.ps1 -Sign gives the command that signs the installer and the uninstaller.
#ifdef SignInstaller
SignTool=phonometrica
SignedUninstaller=yes
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; The main executable and everything windeployqt placed next to it (Qt DLLs, plugins, platforms/, etc.).
; models is excluded on purpose: the VAD model below is taken from the source tree, so the installer
; does not depend on the post-build copy having run in the build directory.
Source: "{#BuildDir}\*";      DestDir: "{app}"; Excludes: "models"; Flags: ignoreversion recursesubdirs createallsubdirs

; Silero VAD model for speech/pause detection (Transcribe dialog, pause detection, and the scripts'
; find_silences() and transcribe()), taken straight from the source tree so that it always matches
; the repository. SpeechDetector::default_vad_model() (speech_tools.cpp) looks for it in <app>\models.
; The wildcard keeps the model version out of this file (it already lives in CMakeLists.txt,
; speech_tools.cpp and pause_detection_widget.cpp): keep only the current ggml-silero-*.bin in the
; source directory.
Source: "{#SourceRoot}\phon\third_party\whisper\models\*.bin"; DestDir: "{app}\models"; Flags: ignoreversion

; License
Source: "{#SourceRoot}\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
