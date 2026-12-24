; wavRely Yggdrasil Plus - Windows installer (Inno Setup 6).
;
; Build from the repository root:
;   iscc /DAppVersion=1.4.0 /DSourceDir=<folder with VST3, Standalone, docs> installer\windows.iss

#ifndef AppVersion
  #define AppVersion "1.4.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\YggdrasilPlus-Windows-x64"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif
#define Product "wavRely Yggdrasil Plus"

[Setup]
; Never change AppId: Windows uses it to recognise upgrades.
AppId={{B1D6A3F2-2C47-4B8E-8E53-9A60C1F7D518}
AppName={#Product}
AppVersion={#AppVersion}
AppVerName={#Product} {#AppVersion}
AppPublisher=wavRely
VersionInfoVersion={#AppVersion}
VersionInfoCompany=wavRely
VersionInfoDescription={#Product} Setup
DefaultDirName={autopf}\wavRely\Yggdrasil Plus
DisableProgramGroupPage=yes
DisableDirPage=yes
PrivilegesRequired=admin
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
UninstallDisplayName={#Product}
OutputDir={#OutputDir}
OutputBaseFilename=wavRely-Yggdrasil-Plus-{#AppVersion}-Windows-x64-Setup

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "plugin"; Description: "VST3 plugin only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (64-bit)"; Types: full plugin custom; Flags: fixed
Name: "standalone"; Description: "Standalone app"; Types: full

[Files]
Source: "{#SourceDir}\VST3\{#Product}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Product}.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#SourceDir}\Standalone\{#Product}.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "{#SourceDir}\*.md"; DestDir: "{app}\Documentation"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#Product}"; Filename: "{app}\{#Product}.exe"; Components: standalone
