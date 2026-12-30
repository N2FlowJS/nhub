; NSIS installer script for nhub (Windows x86_64, per-user matching nbase & nflow)
; Build:
;   makensis /DVERSION=0.1.0 /DSTAGEDIR=nhub-0.1.0-windows-x64 /DOUTFILE=nhub-0.1.0-windows-x64-setup.exe packaging\windows\nhub.nsi

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "StrFunc.nsh"
!include "WinMessages.nsh"
${StrStr}

!ifndef VERSION
  !define VERSION "0.1.1"
!endif
!ifndef STAGEDIR
  !define STAGEDIR "win64-stage"
!endif
!ifndef OUTFILE
  !define OUTFILE "nhub-${VERSION}-windows-x64-setup.exe"
!endif

Name "nhub ${VERSION}"
OutFile "${OUTFILE}"
Unicode True
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\nhub"
InstallDirRegKey HKCU "Software\nhub" "InstallDir"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "nhub"
VIAddVersionKey "CompanyName" "N2FlowJS"
VIAddVersionKey "LegalCopyright" "Copyright (c) 2026 N2FlowJS (MIT License)"
VIAddVersionKey "FileDescription" "nhub Setup (N2FlowJS Central Updater, SHA-256 Verifier & Launcher)"
VIAddVersionKey "FileVersion" "${VERSION}.0"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "OriginalFilename" "nhub-${VERSION}-windows-x64-setup.exe"
VIAddVersionKey "Comments" "https://github.com/N2FlowJS/nhub"

!define MUI_ICON "..\..\assets\nhub.ico"
!define MUI_UNICON "..\..\assets\nhub.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Welcome to nhub ${VERSION} Setup"
!define MUI_WELCOMEPAGE_TEXT "This wizard will install nhub (nhub-studio.exe, nhub-cli.exe) for the current user and add nhub to your User PATH.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\nhub-studio.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch nhub Studio"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "nhub (Studio & CLI)" SecMain
  SectionIn RO

  ; Stop running nhub binaries before replacing files
  nsExec::ExecToLog 'taskkill /IM nhub-studio.exe /F'
  nsExec::ExecToLog 'taskkill /IM nhub-cli.exe /F'
  Sleep 800

  SetOutPath "$INSTDIR"
  SetOverwrite on
  File /r "${STAGEDIR}\bin"
  File /r "${STAGEDIR}\include"
  File /r "${STAGEDIR}\share"

  WriteRegStr HKCU "Software\nhub" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "DisplayName" "nhub ${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "Publisher" "N2FlowJS"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "URLInfoAbout" "https://github.com/N2FlowJS/nhub"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "DisplayIcon" "$INSTDIR\bin\nhub-studio.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "UninstallString" "$\"$INSTDIR\uninstall.exe$\""
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "NoRepair" 1

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub" "EstimatedSize" "$0"

  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\nhub"
  CreateShortcut "$SMPROGRAMS\nhub\nhub Studio.lnk" "$INSTDIR\bin\nhub-studio.exe" "" "$INSTDIR\bin\nhub-studio.exe" 0
  CreateShortcut "$SMPROGRAMS\nhub\Uninstall nhub.lnk" "$INSTDIR\uninstall.exe"
  CreateShortcut "$DESKTOP\nhub Studio.lnk" "$INSTDIR\bin\nhub-studio.exe" "" "$INSTDIR\bin\nhub-studio.exe" 0

  ; Add $INSTDIR\bin to User PATH (HKCU) without duplicates
  ReadRegStr $0 HKCU "Environment" "Path"
  ${StrStr} $2 "$0" "$INSTDIR\bin"
  ${If} $0 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$INSTDIR\bin"
  ${ElseIf} $2 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$0;$INSTDIR\bin"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000
SectionEnd

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /IM nhub-studio.exe /F'
  nsExec::ExecToLog 'taskkill /IM nhub-cli.exe /F'

  Delete "$DESKTOP\nhub Studio.lnk"
  Delete "$SMPROGRAMS\nhub\nhub Studio.lnk"
  Delete "$SMPROGRAMS\nhub\Uninstall nhub.lnk"
  RMDir "$SMPROGRAMS\nhub"

  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\include"
  RMDir /r "$INSTDIR\share"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nhub"
  DeleteRegKey HKCU "Software\nhub"
SectionEnd
