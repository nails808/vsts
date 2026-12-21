; DJDD VST suite - Windows installer (Inno Setup 6)
;
; Two modes, both compiled by CI (.github/workflows/release.yml):
;
; 1. Suite installer (default):
;      ISCC.exe /DSourceDir=<staged VST3 dir> /DStandaloneDir=<staged
;        standalone dir> /DAppVersion=1.0.<run> /O<out dir> installer\djdd.iss
;    Installs every .vst3 bundle under {#SourceDir} into
;    {commoncf64}\VST3\DJDD (C:\Program Files\Common Files\VST3\DJDD),
;    and the standalone apps staged as
;    {#StandaloneDir}\<Product>\<Product>.exe into
;    {commonpf64}\DJDD\<Product> with Start Menu shortcuts.
;    Standalone apps exist ONLY for DJDD-303/808/909/SEQ; CI stages
;    exactly those four (noise.vst3 is also excluded from staging:
;    noise ships with the noise bundle, not this US$20 FX suite).
;
; 2. Per-plugin installer (/DPerPlugin=1):
;      ISCC.exe /DPerPlugin=1 /DProductName="DJDD-303"
;        /DProductId=DJDD-303 /DSourceDir=<dir holding only that .vst3>
;        [/DStandaloneExe=<path to DJDD-303.exe>]
;        /DAppVersion=1.0.<run> /O<out dir> installer\djdd.iss
;    Installs that one VST3 into {commoncf64}\VST3\DJDD. When
;    StandaloneExe is given (303/808/909/SEQ only) it also installs
;    the standalone exe into {commonpf64}\DJDD\<Product> with a
;    Start Menu shortcut. Output is <Product>-Setup.exe, shipped in
;    <Product>-Windows.zip next to README.txt (no bare .vst3).
;
; The defaults below let the suite installer compile from a local
; build too, once bundles have been staged into dist\windows\VST3
; (and standalone exes into dist\windows\Standalone\<Product>\).
;
; Licensing: paid licence only, no demo mode. Plugins output silence
; until the buyer pastes their Gumroad licence key into the
; activation panel.

#ifndef SourceDir
  #define SourceDir "..\dist\windows\VST3"
#endif

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

#ifdef PerPlugin
  #ifndef ProductName
    #error PerPlugin mode requires /DProductName="..."
  #endif
  #ifndef ProductId
    #define ProductId ProductName
  #endif
#endif

[Setup]
#ifdef PerPlugin
AppId=DJDD.{#ProductId}
AppName={#ProductName}
DefaultDirName={commonpf64}\DJDD\{#ProductName}
OutputBaseFilename={#ProductId}-Setup
UninstallDisplayName={#ProductName} (DJDD)
  #ifdef StandaloneExe
UninstallDisplayIcon={app}\{#ProductName}.exe
  #endif
#else
AppId={{8F3A2C41-6D5E-4B7A-9C1F-2E7A5B90D311}
AppName=DJDD VSTs
DefaultDirName={commoncf64}\VST3\DJDD
OutputBaseFilename=DJDD-VSTs-Windows-Setup
UninstallDisplayName=DJDD VSTs
#endif
AppVersion={#AppVersion}
AppPublisher=DJDD
AppPublisherURL=https://djdd.online
DisableDirPage=yes
DisableProgramGroupPage=yes
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin

[Files]
; Each .vst3 is a bundle folder (Contents\x86_64-win\<name>.vst3 inside);
; copy the whole tree, preserving the bundle structure.
Source: "{#SourceDir}\*"; DestDir: "{commoncf64}\VST3\DJDD"; Flags: recursesubdirs createallsubdirs ignoreversion
#ifdef PerPlugin
  #ifdef StandaloneExe
; Standalone app (DJDD-303/808/909/SEQ only) -> Program Files\DJDD\<Product>
Source: "{#StandaloneExe}"; DestDir: "{app}"; Flags: ignoreversion
  #endif
#else
  #ifdef StandaloneDir
; Standalone apps, staged as <Product>\<Product>.exe -> Program Files\DJDD\<Product>
Source: "{#StandaloneDir}\*"; DestDir: "{commonpf64}\DJDD"; Flags: recursesubdirs createallsubdirs ignoreversion
  #endif
#endif

[Icons]
#ifdef PerPlugin
  #ifdef StandaloneExe
Name: "{autoprograms}\DJDD\{#ProductName}"; Filename: "{app}\{#ProductName}.exe"; WorkingDir: "{app}"
  #endif
#else
  #ifdef StandaloneDir
Name: "{autoprograms}\DJDD\DJDD-303"; Filename: "{commonpf64}\DJDD\DJDD-303\DJDD-303.exe"; WorkingDir: "{commonpf64}\DJDD\DJDD-303"
Name: "{autoprograms}\DJDD\DJDD-808"; Filename: "{commonpf64}\DJDD\DJDD-808\DJDD-808.exe"; WorkingDir: "{commonpf64}\DJDD\DJDD-808"
Name: "{autoprograms}\DJDD\DJDD-909"; Filename: "{commonpf64}\DJDD\DJDD-909\DJDD-909.exe"; WorkingDir: "{commonpf64}\DJDD\DJDD-909"
Name: "{autoprograms}\DJDD\DJDD-SEQ"; Filename: "{commonpf64}\DJDD\DJDD-SEQ\DJDD-SEQ.exe"; WorkingDir: "{commonpf64}\DJDD\DJDD-SEQ"
  #endif
#endif

[Messages]
#ifdef PerPlugin
  #ifdef StandaloneExe
WelcomeLabel2=This will install {#ProductName} (VST3 plugin + standalone app) on your computer.%n%nThe plugin installs to C:\Program Files\Common Files\VST3\DJDD and the standalone app to C:\Program Files\DJDD\{#ProductName}, with a Start Menu shortcut under DJDD. After installing, rescan plugins in your DAW.%n%n{#ProductName} is a paid plugin with no demo mode: it stays silent until you paste the licence key from your Gumroad receipt into the activation panel.
  #else
WelcomeLabel2=This will install the {#ProductName} VST3 plugin on your computer.%n%nIt installs to C:\Program Files\Common Files\VST3\DJDD. After installing, rescan plugins in your DAW.%n%n{#ProductName} is a paid plugin with no demo mode: it stays silent until you paste the licence key from your Gumroad receipt into the activation panel.
  #endif
#else
WelcomeLabel2=This will install the DJDD VST3 plugin suite on your computer, plus the DJDD-303, DJDD-808, DJDD-909 and DJDD-SEQ standalone apps.%n%nPlugins install to C:\Program Files\Common Files\VST3\DJDD; standalone apps to C:\Program Files\DJDD with Start Menu shortcuts under DJDD. After installing, rescan plugins in your DAW.%n%nDJDD plugins are paid plugins with no demo mode: each stays silent until you paste the licence key from your Gumroad receipt into its activation panel.
#endif
