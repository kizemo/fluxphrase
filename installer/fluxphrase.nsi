; FluxPhrase 1.0.0 installer (NSIS 3 / Unicode).
; - Default install dir: D:\Program Files\fluxphrase (created if missing).
; - Program and user data share the same folder: config.yaml / phrases.yaml are
;   created next to FluxPhrase.exe on first run, so $INSTDIR is granted Modify
;   rights to the built-in Users group (SID form, locale independent).
; - UI text is English only: the installer is not translated, and English avoids
;   mojibake on systems whose ANSI code page is not Chinese.
; - Uninstall keeps user data: only program files and shortcuts are deleted; the
;   folder is removed only when no data file is left in it.
; This file is pure ASCII (NSIS reads BOM-less scripts with the ANSI code page).

Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel admin
Name "FluxPhrase"
OutFile "..\release\FluxPhrase-1.0.0-setup.exe"
InstallDir "D:\Program Files\fluxphrase"
InstallDirRegKey HKLM "Software\FluxPhrase" "InstallDir"
BrandingText "FluxPhrase 1.0.0"
ShowInstDetails show

VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "FluxPhrase"
VIAddVersionKey "ProductVersion" "1.0.0"
VIAddVersionKey "FileVersion" "1.0.0"
VIAddVersionKey "FileDescription" "FluxPhrase Setup"
VIAddVersionKey "CompanyName" "FluxPhrase"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 FluxPhrase"

!include "MUI2.nsh"

!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\FluxPhrase.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start FluxPhrase now"
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "FluxPhrase" SecMain
  SectionIn RO
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  SetOverwrite on
  File "..\build\Release\FluxPhrase.exe"

  ; Users may write config.yaml / phrases.yaml next to the exe. SID form works on
  ; every locale; "$INSTDIR" is quoted because the path contains a space.
  nsExec::ExecToLog 'icacls "$INSTDIR" /grant *S-1-5-32-545:(OI)(CI)M'

  CreateShortCut "$SMPROGRAMS\FluxPhrase.lnk" "$INSTDIR\FluxPhrase.exe"
  CreateShortCut "$DESKTOP\FluxPhrase.lnk" "$INSTDIR\FluxPhrase.exe"

  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKLM "Software\FluxPhrase" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\FluxPhrase" "Version" "1.0.0"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "DisplayName" "FluxPhrase"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "DisplayVersion" "1.0.0"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "Publisher" "FluxPhrase"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "DisplayIcon" "$INSTDIR\FluxPhrase.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
                "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
                "NoRepair" 1

  ; Approximate installed size in KB (exe is ~760 KB + uninstaller).
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
                "EstimatedSize" 900
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  Delete "$INSTDIR\FluxPhrase.exe"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$SMPROGRAMS\FluxPhrase.lnk"
  Delete "$DESKTOP\FluxPhrase.lnk"

  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase"
  DeleteRegKey HKLM "Software\FluxPhrase"

  ; Keep config.yaml / phrases.yaml: RMDir only succeeds for an empty folder.
  RMDir "$INSTDIR"
  IfFileExists "$INSTDIR\*.*" 0 +2
    MessageBox MB_ICONINFORMATION "User data was kept in:$\r$\n$INSTDIR"
SectionEnd