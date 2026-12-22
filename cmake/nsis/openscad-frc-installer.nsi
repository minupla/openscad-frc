; OpenSCAD FRC Windows x86_64 NSIS Installer
; Compile-time defines:
;   VERSION     - Display version string (e.g. "1.3.0")
;   VI_VERSION  - 4-part numeric version string (e.g. "1.3.0.0")
;   STAGE_DIR   - Staged OpenSCAD-FRC bundle directory
;   OUT_FILE    - Output installer executable path
;   REPO_DIR    - Repository root directory

!ifndef VERSION
  !error "VERSION must be defined via -DVERSION=..."
!endif
!ifndef VI_VERSION
  !error "VI_VERSION must be defined via -DVI_VERSION=..."
!endif
!ifndef STAGE_DIR
  !error "STAGE_DIR must be defined via -DSTAGE_DIR=..."
!endif
!ifndef OUT_FILE
  !error "OUT_FILE must be defined via -DOUT_FILE=..."
!endif
!ifndef REPO_DIR
  !error "REPO_DIR must be defined via -DREPO_DIR=..."
!endif

Unicode True
ManifestDPIAware true
SetCompressor /SOLID lzma
SetCompressorDictSize 32

Name "OpenSCAD FRC ${VERSION}"
OutFile "${OUT_FILE}"
BrandingText "OpenSCAD FRC v${VERSION} (64-bit)"

VIProductVersion "${VI_VERSION}"
VIAddVersionKey "ProductName" "OpenSCAD FRC"
VIAddVersionKey "CompanyName" "Team 2702 Rebels / OpenSCAD FRC"
VIAddVersionKey "FileDescription" "OpenSCAD FRC Windows Installer"
VIAddVersionKey "FileVersion" "${VI_VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "GNU General Public License v2.0 or later"

!define APP_NAME "OpenSCAD FRC"
!define REG_KEY "Software\OpenSCAD-FRC"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenSCAD-FRC"
!define FILE_PROGID "OpenSCAD.FRC.scad"

!define MULTIUSER_EXECUTIONLEVEL Standard
!define MULTIUSER_EXECUTIONLEVEL_ALLUSERS
!define MULTIUSER_MUI
!define MULTIUSER_INSTALLMODE_COMMANDLINE
!define MULTIUSER_USE_PROGRAMFILES64
!define MULTIUSER_INSTALLMODE_DEFAULT_CURRENTUSER
!define MULTIUSER_INSTALLMODE_INSTDIR "OpenSCAD-FRC"
!define MULTIUSER_INSTALLMODE_INSTDIR_REGISTRY_KEY "${REG_KEY}"
!define MULTIUSER_INSTALLMODE_INSTDIR_REGISTRY_VALUENAME "Install_Dir"

!include "MultiUser.nsh"
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"
!include "Sections.nsh"
!include "WinMessages.nsh"
!include "x64.nsh"

!define MUI_ABORTWARNING
!define MUI_ICON "${REPO_DIR}\resources\icons\openscad.ico"
!define MUI_UNICON "${REPO_DIR}\resources\icons\openscad.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\openscad.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch OpenSCAD FRC"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${REPO_DIR}\COPYING"
!insertmacro MULTIUSER_PAGE_INSTALLMODE
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Var CmdLineInstDir
Var IsSmokeTest
Var PathScope

Function ParseSmokeFlag
  StrCpy $IsSmokeTest "0"
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} "$R0" "/PORTABLE_SMOKE" $R1
  ${IfNot} ${Errors}
    StrCpy $IsSmokeTest "1"
  ${EndIf}
FunctionEnd

Function un.ParseSmokeFlag
  StrCpy $IsSmokeTest "0"
  ${un.GetParameters} $R0
  ClearErrors
  ${un.GetOptions} "$R0" "/PORTABLE_SMOKE" $R1
  ${IfNot} ${Errors}
    StrCpy $IsSmokeTest "1"
  ${EndIf}
FunctionEnd

Section "OpenSCAD FRC & COTS Library (required)" SecCore
  SectionIn RO
  SetOutPath "$INSTDIR"
  File /r "${STAGE_DIR}\*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ${If} $IsSmokeTest == "0"
    WriteRegStr SHCTX "${REG_KEY}" "Install_Dir" "$INSTDIR"
    WriteRegStr SHCTX "${REG_KEY}" "Version" "${VERSION}"

    WriteRegStr SHCTX "${UNINST_KEY}" "DisplayName" "${APP_NAME} ${VERSION}"
    WriteRegStr SHCTX "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr SHCTX "${UNINST_KEY}" "Publisher" "Team 2702 Rebels / OpenSCAD FRC"
    WriteRegStr SHCTX "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\openscad.exe,0"
    WriteRegStr SHCTX "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr SHCTX "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe" /$MultiUser.InstallMode'
    WriteRegStr SHCTX "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /$MultiUser.InstallMode /S'
    WriteRegStr SHCTX "${UNINST_KEY}" "URLInfoAbout" "https://github.com/minupla/openscad-frc"
    WriteRegDWORD SHCTX "${UNINST_KEY}" "NoModify" 1
    WriteRegDWORD SHCTX "${UNINST_KEY}" "NoRepair" 1

    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    IntFmt $0 "0x%08X" $0
    WriteRegDWORD SHCTX "${UNINST_KEY}" "EstimatedSize" "$0"

    WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\openscad.exe" "" "$INSTDIR\openscad.exe"
    WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\openscad.exe" "Path" "$INSTDIR"
    WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\openscad-frc.exe" "" "$INSTDIR\openscad.exe"
    WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\openscad-frc.exe" "Path" "$INSTDIR"
  ${EndIf}
SectionEnd

Section "Start Menu Shortcuts" SecStartMenu
  ${If} $IsSmokeTest == "0"
    CreateDirectory "$SMPROGRAMS\OpenSCAD FRC"
    CreateShortcut "$SMPROGRAMS\OpenSCAD FRC\OpenSCAD FRC.lnk" "$INSTDIR\openscad.exe" "" "$INSTDIR\openscad.exe" 0
    CreateShortcut "$SMPROGRAMS\OpenSCAD FRC\Uninstall OpenSCAD FRC.lnk" "$INSTDIR\Uninstall.exe" "/$MultiUser.InstallMode" "$INSTDIR\icons\openscad.ico" 0
  ${EndIf}
SectionEnd

Section "Desktop Shortcut" SecDesktop
  ${If} $IsSmokeTest == "0"
    CreateShortcut "$DESKTOP\OpenSCAD FRC.lnk" "$INSTDIR\openscad.exe" "" "$INSTDIR\openscad.exe" 0
  ${EndIf}
SectionEnd

Section "Associate .scad files with OpenSCAD FRC" SecFileAssoc
  ${If} $IsSmokeTest == "0"
    WriteRegStr SHCTX "Software\Classes\${FILE_PROGID}" "" "OpenSCAD FRC Design"
    WriteRegStr SHCTX "Software\Classes\${FILE_PROGID}\DefaultIcon" "" "$INSTDIR\icons\openscad_doc.ico,0"
    WriteRegStr SHCTX "Software\Classes\${FILE_PROGID}\shell\open\command" "" '"$INSTDIR\openscad.exe" "%1"'

    ReadRegStr $0 SHCTX "Software\Classes\.scad" ""
    ${If} $0 != ""
    ${AndIf} $0 != "${FILE_PROGID}"
      WriteRegStr SHCTX "Software\Classes\.scad" "OpenSCAD_FRC_Backup" "$0"
    ${EndIf}
    WriteRegStr SHCTX "Software\Classes\.scad" "" "${FILE_PROGID}"
    WriteRegNone SHCTX "Software\Classes\.scad\OpenWithProgids" "${FILE_PROGID}"

    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  ${EndIf}
SectionEnd

Section "Add OpenSCAD FRC to PATH" SecPath
  ${If} $IsSmokeTest == "0"
    ${If} $MultiUser.InstallMode == "AllUsers"
      StrCpy $PathScope "Machine"
    ${Else}
      StrCpy $PathScope "User"
    ${EndIf}

    System::Call 'kernel32::SetEnvironmentVariable(t "OPENSCAD_FRC_INSTDIR", t "$INSTDIR")'
    System::Call 'kernel32::SetEnvironmentVariable(t "OPENSCAD_FRC_PATH_SCOPE", t "$PathScope")'
    nsExec::ExecToLog 'powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "$$s = $$env:OPENSCAD_FRC_PATH_SCOPE; $$d = $$env:OPENSCAD_FRC_INSTDIR.TrimEnd([char]92); $$cur = [Environment]::GetEnvironmentVariable(\"Path\", $$s); if ($$null -eq $$cur) { $$cur = \"\" }; $$parts = @($$cur -split \";\" | Where-Object { $$_ -ne \"\" }); if (-not ($$parts | Where-Object { $$_.TrimEnd([char]92) -ieq $$d })) { $$parts += $$d; [Environment]::SetEnvironmentVariable(\"Path\", ($$parts -join \";\"), $$s) }"'
    Pop $0
    SendMessage ${HWND_BROADCAST} ${WM_WININICHANGE} 0 "STR:Environment" /TIMEOUT=5000
  ${EndIf}
SectionEnd

Section /o "Sync Antigravity AI Plugin (~/.gemini)" SecAntigravity
  ${If} $IsSmokeTest == "0"
    InitPluginsDir
    StrCpy $R1 "$PROFILE\.gemini\config\plugins\openscad-frc"
    ${If} ${FileExists} "$R1\server\external_cad_bridge.py"
      CopyFiles /SILENT "$R1\server\external_cad_bridge.py" "$PLUGINSDIR\external_cad_bridge.py.bak"
    ${EndIf}
    CreateDirectory "$R1"
    CopyFiles /SILENT "$INSTDIR\antigravity-plugin\openscad-frc\*.*" "$R1"
    ${If} ${FileExists} "$PLUGINSDIR\external_cad_bridge.py.bak"
      CreateDirectory "$R1\server"
      CopyFiles /SILENT "$PLUGINSDIR\external_cad_bridge.py.bak" "$R1\server\external_cad_bridge.py"
    ${EndIf}
  ${EndIf}
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} "Installs OpenSCAD FRC, Qt6 runtime DLLs, OpenCASCADE STEP support, bundled libraries/frc/ COTS modules, shaders, templates, examples, and documentation."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartMenu} "Creates Start Menu shortcuts for OpenSCAD FRC and its uninstaller."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Creates a shortcut to OpenSCAD FRC on the Desktop."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecFileAssoc} "Associates .scad design files with OpenSCAD FRC and assigns the document icon."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecPath} "Adds the installation folder to PATH so openscad.exe is accessible from terminals and AI tools."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecAntigravity} "Installs or updates the OpenSCAD FRC plugin in ~/.gemini/config/plugins/openscad-frc while preserving any custom server/external_cad_bridge.py."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function .onInit
  ; Preserve explicit /D=<dir> before MULTIUSER_INIT resets $INSTDIR
  StrCpy $CmdLineInstDir "$INSTDIR"
  !insertmacro MULTIUSER_INIT
  ${If} $CmdLineInstDir != ""
    StrCpy $INSTDIR "$CmdLineInstDir"
  ${EndIf}

  ${If} ${RunningX64}
    SetRegView 64
  ${EndIf}

  Call ParseSmokeFlag

  ; Auto-select Antigravity plugin sync when ~/.gemini exists
  ${If} ${FileExists} "$PROFILE\.gemini\*.*"
    SectionSetFlags ${SecAntigravity} ${SF_SELECTED}
  ${EndIf}
FunctionEnd

Function un.onInit
  !insertmacro MULTIUSER_UNINIT
  ${If} ${RunningX64}
    SetRegView 64
  ${EndIf}
  Call un.ParseSmokeFlag
FunctionEnd

Section "Uninstall"
  RMDir /r "$INSTDIR\plugins"
  RMDir /r "$INSTDIR\libraries"
  RMDir /r "$INSTDIR\shaders"
  RMDir /r "$INSTDIR\color-schemes"
  RMDir /r "$INSTDIR\fonts"
  RMDir /r "$INSTDIR\templates"
  RMDir /r "$INSTDIR\examples"
  RMDir /r "$INSTDIR\doc"
  RMDir /r "$INSTDIR\icons"
  RMDir /r "$INSTDIR\antigravity-plugin"

  Delete "$INSTDIR\openscad.exe"
  Delete "$INSTDIR\openscad.com"
  Delete "$INSTDIR\*.dll"
  Delete "$INSTDIR\qt.conf"
  Delete "$INSTDIR\COPYING"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"

  ${If} $IsSmokeTest == "0"
    Delete "$SMPROGRAMS\OpenSCAD FRC\OpenSCAD FRC.lnk"
    Delete "$SMPROGRAMS\OpenSCAD FRC\Uninstall OpenSCAD FRC.lnk"
    RMDir "$SMPROGRAMS\OpenSCAD FRC"
    Delete "$DESKTOP\OpenSCAD FRC.lnk"

    ; Restore or remove .scad association
    ReadRegStr $0 SHCTX "Software\Classes\.scad" ""
    ${If} $0 == "${FILE_PROGID}"
      ReadRegStr $1 SHCTX "Software\Classes\.scad" "OpenSCAD_FRC_Backup"
      ${If} $1 != ""
        WriteRegStr SHCTX "Software\Classes\.scad" "" "$1"
        DeleteRegValue SHCTX "Software\Classes\.scad" "OpenSCAD_FRC_Backup"
      ${Else}
        DeleteRegValue SHCTX "Software\Classes\.scad" ""
      ${EndIf}
    ${EndIf}
    DeleteRegValue SHCTX "Software\Classes\.scad\OpenWithProgids" "${FILE_PROGID}"
    DeleteRegKey SHCTX "Software\Classes\${FILE_PROGID}"
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'

    ; Remove install dir from PATH
    ${If} $MultiUser.InstallMode == "AllUsers"
      StrCpy $PathScope "Machine"
    ${Else}
      StrCpy $PathScope "User"
    ${EndIf}
    System::Call 'kernel32::SetEnvironmentVariable(t "OPENSCAD_FRC_INSTDIR", t "$INSTDIR")'
    System::Call 'kernel32::SetEnvironmentVariable(t "OPENSCAD_FRC_PATH_SCOPE", t "$PathScope")'
    nsExec::ExecToLog 'powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "$$s = $$env:OPENSCAD_FRC_PATH_SCOPE; $$d = $$env:OPENSCAD_FRC_INSTDIR.TrimEnd([char]92); $$cur = [Environment]::GetEnvironmentVariable(\"Path\", $$s); if ($$null -ne $$cur) { $$parts = @($$cur -split \";\" | Where-Object { $$_ -ne \"\" -and $$_.TrimEnd([char]92) -ine $$d }); [Environment]::SetEnvironmentVariable(\"Path\", ($$parts -join \";\"), $$s) }"'
    Pop $0
    SendMessage ${HWND_BROADCAST} ${WM_WININICHANGE} 0 "STR:Environment" /TIMEOUT=5000

    DeleteRegKey SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\openscad.exe"
    DeleteRegKey SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\openscad-frc.exe"
    DeleteRegKey SHCTX "${REG_KEY}"
    DeleteRegKey SHCTX "${UNINST_KEY}"
  ${EndIf}
SectionEnd
