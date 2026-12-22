; Установка RSE для текущего пользователя. Источник — проверенное содержимое
; автономного ZIP из installer.py. Каталог user-data принадлежит пользователю.
#ifndef Payload
  #error Build with python -m compat.tools.installer
#endif
[Setup]
AppId={{6C85DC70-299A-43B5-92E1-17F261D6543D}
AppName=Retro Seamless Engine
AppVersion=1.0.0
AppPublisher=Andrey Komarov
AppPublisherURL=https://andqaz.github.io/retro-seamless-engine/
AppSupportURL=https://github.com/andqaz/retro-seamless-engine/issues
AppUpdatesURL=https://github.com/andqaz/retro-seamless-engine/releases
VersionInfoVersion=1.0.0.0
VersionInfoProductName=Retro Seamless Engine
VersionInfoDescription=RSE Setup
DefaultDirName={localappdata}\Programs\Retro Seamless Engine
DefaultGroupName=Retro Seamless Engine
PrivilegesRequired=lowest
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.22000
WizardStyle=modern
DisableProgramGroupPage=yes
SetupIconFile={#Payload}\resources\RSE.ico
LicenseFile={#Payload}\LICENSE.txt
UninstallDisplayIcon={app}\RSE.exe
UninstallDisplayName=Retro Seamless Engine
Compression=lzma2/normal
SolidCompression=yes
RestartApplications=no
OutputBaseFilename=RSE-1.0.0-Setup-x64

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\Retro Seamless Engine"; Filename: "{app}\RSE.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Retro Seamless Engine"; Filename: "{app}\RSE.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\RSE.exe"; Description: "{cm:LaunchProgram,Retro Seamless Engine}"; Flags: nowait postinstall skipifsilent
