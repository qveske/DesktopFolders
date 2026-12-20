Unicode true
!include MUI2.nsh
!include LogicLib.nsh

!define APPNAME "Desktop Folders"
!ifndef DF_RELEASE_VERSION
  !define DF_RELEASE_VERSION "0.14.1"
!endif
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\DesktopFolders"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"

Name "${APPNAME}"
OutFile "DesktopFolders-Setup-${DF_RELEASE_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\DesktopFolders"
InstallDirRegKey HKCU "Software\DesktopFolders" "InstallDir"
RequestExecutionLevel user
BrandingText "Desktop Folders ${DF_RELEASE_VERSION} - Vladislav Ponamarev (qveske)"

!define MUI_ICON "app.ico"
!define MUI_UNICON "app.ico"
!define MUI_ABORTWARNING
!define MUI_LANGDLL_ALWAYSSHOW

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\DesktopFolders.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Russian"
!insertmacro MUI_LANGUAGE "English"

LangString NAME_MAIN ${LANG_RUSSIAN} "Desktop Folders (обязательно)"
LangString NAME_MAIN ${LANG_ENGLISH} "Desktop Folders (required)"
LangString NAME_DESK ${LANG_RUSSIAN} "Ярлык на рабочем столе"
LangString NAME_DESK ${LANG_ENGLISH} "Desktop shortcut"
LangString NAME_RUN ${LANG_RUSSIAN} "Запускать вместе с Windows"
LangString NAME_RUN ${LANG_ENGLISH} "Start with Windows"
LangString DELDATA ${LANG_RUSSIAN} "Удалить также настройки и резервные копии?"
LangString DELDATA ${LANG_ENGLISH} "Also delete settings and backups?"
LangString DIRNOTE ${LANG_RUSSIAN} "Выберите папку, в которую у вас есть право записи (по умолчанию - профиль пользователя). Администратор не нужен."
LangString DIRNOTE ${LANG_ENGLISH} "Choose a folder you can write to (default is your user profile). Administrator rights are not needed."

!macro StopApp
  FindWindow $0 "DFMain"
  ${If} $0 <> 0
    SendMessage $0 0x10 0 0 /TIMEOUT=3000
    Sleep 800
  ${EndIf}
!macroend

Function .onInit
  !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Function un.onInit
  !insertmacro MUI_UNGETLANGUAGE
FunctionEnd

Section "$(NAME_MAIN)" SecMain
  SectionIn RO
  !insertmacro StopApp
  SetOutPath "$INSTDIR"
  File "DesktopFolders.exe"
  File "README.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Desktop Folders.lnk" "$INSTDIR\DesktopFolders.exe"
  WriteRegStr HKCU "Software\DesktopFolders" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNKEY}" "DisplayName" "${APPNAME}"
  WriteRegStr HKCU "${UNKEY}" "DisplayVersion" "${DF_RELEASE_VERSION}"
  WriteRegStr HKCU "${UNKEY}" "Publisher" "Vladislav Ponamarev (qveske)"
  WriteRegStr HKCU "${UNKEY}" "URLInfoAbout" "https://github.com/qveske/"
  WriteRegStr HKCU "${UNKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\DesktopFolders.exe"
  WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNKEY}" "NoModify" 1
SectionEnd

Section /o "$(NAME_DESK)" SecDesk
  CreateShortcut "$DESKTOP\Desktop Folders.lnk" "$INSTDIR\DesktopFolders.exe"
SectionEnd

Section "$(NAME_RUN)" SecRun
  WriteRegStr HKCU "${RUNKEY}" "DesktopFolders" '"$INSTDIR\DesktopFolders.exe"'
SectionEnd

Section Uninstall
  !insertmacro StopApp
  ExecWait '"$INSTDIR\DesktopFolders.exe" --release-all'
  Delete "$INSTDIR\DesktopFolders.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Desktop Folders.lnk"
  Delete "$DESKTOP\Desktop Folders.lnk"
  DeleteRegValue HKCU "${RUNKEY}" "DesktopFolders"
  DeleteRegKey HKCU "${UNKEY}"
  DeleteRegKey HKCU "Software\DesktopFolders"
  MessageBox MB_YESNO|MB_ICONQUESTION "$(DELDATA)" IDNO +2
  RMDir /r "$APPDATA\DesktopFolders"
SectionEnd
