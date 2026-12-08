; FluxPhrase 1.2.1 installer (NSIS 3 / Unicode).
; - Default install dir: D:\Program Files\FluxPhrase when D: is a fixed
;   drive, otherwise $PROGRAMFILES64\FluxPhrase (created if missing).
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

; Release builds may override this to avoid replacing an exe used by a soak test.
!ifndef FLUXPHRASE_EXE
!define FLUXPHRASE_EXE "..\build\Release\FluxPhrase.exe"
!endif
RequestExecutionLevel admin
Name "FluxPhrase"
OutFile "..\release\FluxPhrase-1.2.1-setup.exe"
InstallDir "$PROGRAMFILES64\FluxPhrase"
InstallDirRegKey HKLM "Software\FluxPhrase" "InstallDir"

; T25: prefer D:\Program Files\FluxPhrase when D: is a fixed drive.
; Only override the built-in defaults; keep a remembered InstallDirRegKey
; path or a user-chosen /D= directory untouched.
!include "LogicLib.nsh"
Function .onInit
  System::Call 'kernel32::GetDriveTypeW(w "D:\") i .r0'
  ${If} $0 == 3 ; DRIVE_FIXED (skip CD-ROM / removable / network drives)
    ${If} $INSTDIR == ""
    ${OrIf} $INSTDIR == "$PROGRAMFILES64\FluxPhrase"
    ${OrIf} $INSTDIR == "D:\Program Files\fluxphrase"
      StrCpy $INSTDIR "D:\Program Files\FluxPhrase"
    ${EndIf}
  ${EndIf}
FunctionEnd

BrandingText "FluxPhrase 1.2.1"
ShowInstDetails show

VIProductVersion "1.2.1.0"
VIAddVersionKey "ProductName" "FluxPhrase"
VIAddVersionKey "ProductVersion" "1.2.1"
VIAddVersionKey "FileVersion" "1.2.1"
VIAddVersionKey "FileDescription" "FluxPhrase Setup"
VIAddVersionKey "CompanyName" "FluxPhrase"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 FluxPhrase"

!include "MUI2.nsh"

!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$WINDIR\explorer.exe"
!define MUI_FINISHPAGE_RUN_PARAMETERS "$INSTDIR\FluxPhrase.exe"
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
  ; Overwrite install: a running instance holds FluxPhrase.exe open and File
  ; would fail. End it first; user data is written eagerly, nothing is lost.
  nsExec::ExecToLog 'taskkill /F /IM FluxPhrase.exe'
  Sleep 300
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  SetOverwrite on
  File "${FLUXPHRASE_EXE}"

  ; Users may write config.yaml / phrases.yaml next to the exe. SID form works on
  ; every locale; "$INSTDIR" is quoted because the path contains a space.
  nsExec::ExecToLog 'icacls "$INSTDIR" /grant *S-1-5-32-545:(OI)(CI)M'

  CreateShortCut "$SMPROGRAMS\FluxPhrase.lnk" "$INSTDIR\FluxPhrase.exe"
  CreateShortCut "$DESKTOP\FluxPhrase.lnk" "$INSTDIR\FluxPhrase.exe"

  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKLM "Software\FluxPhrase" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\FluxPhrase" "Version" "1.2.1"

  ; T25: start with Windows by default (per-user HKCU Run, no admin needed at
  ; logon). The app re-syncs this value from config.yaml on every launch.
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "FluxPhrase" '"$INSTDIR\FluxPhrase.exe"'

  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "DisplayName" "FluxPhrase"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FluxPhrase" \
              "DisplayVersion" "1.2.1"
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
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "FluxPhrase"

  ; Keep config.yaml / phrases.yaml: RMDir only succeeds for an empty folder.
  RMDir "$INSTDIR"
  IfFileExists "$INSTDIR\*.*" 0 +2
    MessageBox MB_ICONINFORMATION "User data was kept in:$\r$\n$INSTDIR"
SectionEnd