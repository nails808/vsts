; DJDD VST suite - Windows installer (Inno Setup 6)
;
; Installs every .vst3 bundle found under {#SourceDir} into
; (CI staging excludes noise.vst3: noise ships with the noise bundle,
; not this US$20 FX suite installer.)
; {commoncf64}\VST3\DJDD  (i.e. C:\Program Files\Common Files\VST3\DJDD).
;
; CI compiles this with:
;   ISCC.exe /DSourceDir=<staged VST3 dir> /DAppVersion=1.0.<run> /O<out dir> installer\djdd.iss
; The defaults below let it compile from a local build too, once the
; VST3 bundles have been staged into dist\windows\VST3.

#ifndef SourceDir
  #define SourceDir "..\dist\windows\VST3"
#endif

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

[Setup]
AppId={{8F3A2C41-6D5E-4B7A-9C1F-2E7A5B90D311}
AppName=DJDD VSTs
AppVersion={#AppVersion}
AppPublisher=DJDD
AppPublisherURL=https://djdd.online
DefaultDirName={commoncf64}\VST3\DJDD
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputBaseFilename=DJDD-VSTs-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName=DJDD VSTs

[Files]
; Each .vst3 is a bundle folder (Contents\x86_64-win\<name>.vst3 inside);
; copy the whole tree, preserving the bundle structure.
Source: "{#SourceDir}\*"; DestDir: "{commoncf64}\VST3\DJDD"; Flags: recursesubdirs createallsubdirs ignoreversion

[Messages]
WelcomeLabel2=This will install the DJDD VST3 plugin suite on your computer.%n%nAfter installing, rescan plugins in your DAW. Each plugin runs in demo mode (soft noise burst every 20 seconds) until you enter your Gumroad licence key.
