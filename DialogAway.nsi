; DialogAway 1.3 - Nullsoft Scriptable Install System 3.x
; Compile with makensis DialogAway.nsi from this folder.
Unicode true
!include "MUI2.nsh"
!include "WinVer.nsh"
!include "LogicLib.nsh"

Name "DialogAway 1.3"
OutFile "DialogAway-1.3-Setup.exe"
InstallDir "$LOCALAPPDATA\DialogAway"
InstallDirRegKey HKCU "Software\DialogAway" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ShowInstDetails show
ShowUninstDetails show
BrandingText "DialogAway 1.3"
VIProductVersion "1.3.0.0"
VIAddVersionKey /LANG=1033 "ProductName" "DialogAway"
VIAddVersionKey /LANG=1033 "FileDescription" "DialogAway setup"
VIAddVersionKey /LANG=1033 "FileVersion" "1.3.0.0"
VIAddVersionKey /LANG=1033 "ProductVersion" "1.3"
VIAddVersionKey /LANG=1033 "LegalCopyright" "MIT license"

!define MUI_ICON "DialogAway-setup.ico"
!define MUI_UNICON "DialogAway-setup.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\DialogAway.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start DialogAway in the notification area"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"

Function .onInit
    SetShellVarContext current
    ${IfNot} ${AtLeastWin7}
        MessageBox MB_OK|MB_ICONSTOP "DialogAway requires Windows 7 or later."
        Abort
    ${EndIf}
FunctionEnd

Function EnsureClosed
    retry:
    FindWindow $0 "DialogAway.Main.1"
    StrCmp $0 0 done
    IfSilent cancel
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "DialogAway is still running. Right-click its tray icon and choose Exit, then click Retry." IDRETRY retry
    cancel:
    Abort
    done:
FunctionEnd

Section "DialogAway (required)" SEC_MAIN
    SectionIn RO
    Call EnsureClosed
    SetShellVarContext current
    SetOutPath "$INSTDIR"
    SetOverwrite on
    File "DialogAway.exe"
    File "readme.md"
    File "screenshot.png"
    File "LICENSE.txt"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    ; No elevation required; existing rules are never overwritten by setup.
    WriteRegStr HKCU "Software\DialogAway" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "DisplayName" "DialogAway"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "DisplayVersion" "1.3"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "DisplayIcon" "$INSTDIR\DialogAway.exe,0"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway" "NoRepair" 1
    CreateShortcut "$SMPROGRAMS\DialogAway.lnk" "$INSTDIR\DialogAway.exe" "--show" "$INSTDIR\DialogAway.exe" 0
SectionEnd

Function un.onInit
    SetShellVarContext current
    retry:
    FindWindow $0 "DialogAway.Main.1"
    StrCmp $0 0 done
    IfSilent cancel
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Exit DialogAway from its tray menu before uninstalling, then click Retry." IDRETRY retry
    cancel:
    Abort
    done:
FunctionEnd

Section "Uninstall"
    SetShellVarContext current
    Delete "$SMPROGRAMS\DialogAway.lnk"
    ; Remove only the logon entry owned by this installed copy.
    ReadRegStr $0 HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "DialogAway"
    StrCmp $0 '$\"$INSTDIR\DialogAway.exe$\" --tray' 0 keep_startup
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "DialogAway"
    keep_startup:
    Delete "$INSTDIR\DialogAway.exe"
    Delete "$INSTDIR\readme.md"
    Delete "$INSTDIR\screenshot.png"
    Delete "$INSTDIR\README.txt"
    Delete "$INSTDIR\LICENSE.txt"
    Delete "$INSTDIR\Uninstall.exe"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DialogAway"
    DeleteRegKey HKCU "Software\DialogAway"
    ; Preserve DialogAway.rules (and any other user files). Only remove an empty directory.
    RMDir "$INSTDIR"
SectionEnd
