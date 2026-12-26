Unicode true
ManifestDPIAware true
RequestExecutionLevel user
SetCompressor /SOLID lzma

!include MUI2.nsh
!include FileFunc.nsh
!include LogicLib.nsh

!define APP_NAME "Vox"
!define APP_EXE "Vox.exe"
!define UNINSTALLER "Uninstall Vox.exe"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vox"
!define LINK_KEY "Software\Classes\vox"
!define WINDOW_CLASS "vox.main"
!define INSTANCE_MUTEX "Local\vox.instance"
!define INSTALL_MUTEX "Local\vox.install"
!define CURRENT_DIR "current"
!define NEXT_DIR "next"
!define PARTIAL_DIR "next.partial"
!define OLD_DIR "old"
!define CLOSE_POLL_MS 200
!define CLOSE_POLLS 50

Name "${APP_NAME}"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\${APP_NAME}"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
BrandingText "${APP_NAME} ${VERSION}"
ShowInstDetails nevershow
ShowUninstDetails nevershow

Var updating

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"

!define MUI_PAGE_CUSTOMFUNCTION_PRE skipWhenUpdating
!insertmacro MUI_PAGE_DIRECTORY
!define MUI_PAGE_CUSTOMFUNCTION_PRE appendAppFolder
!insertmacro MUI_PAGE_INSTFILES
!define MUI_PAGE_CUSTOMFUNCTION_PRE skipWhenUpdating
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_WELCOME
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "TradChinese"
!insertmacro MUI_LANGUAGE "SimpChinese"

LangString appRunning ${LANG_ENGLISH} "Vox is running.$\r$\n$\r$\nClick OK to close Vox and continue."
LangString appRunning ${LANG_TRADCHINESE} "Vox 正在執行。$\r$\n$\r$\n按「確定」會關閉 Vox 並繼續。"
LangString appRunning ${LANG_SIMPCHINESE} "Vox 正在运行。$\r$\n$\r$\n点击“确定”会关闭 Vox 并继续。"
LangString appHung ${LANG_ENGLISH} "Vox isn't responding.$\r$\n$\r$\nClick OK to force Vox to close and continue."
LangString appHung ${LANG_TRADCHINESE} "Vox 沒有回應。$\r$\n$\r$\n按「確定」會強制結束 Vox 並繼續。"
LangString appHung ${LANG_SIMPCHINESE} "Vox 没有响应。$\r$\n$\r$\n点击“确定”会强制结束 Vox 并继续。"
LangString appStuck ${LANG_ENGLISH} "Vox still didn't close. Close any other Vox, or restart Windows, and try again."
LangString appStuck ${LANG_TRADCHINESE} "Vox 還是沒有關閉。請關掉其他的 Vox，或重新開機後再試一次。"
LangString appStuck ${LANG_SIMPCHINESE} "Vox 还是没有关闭。请关掉其他的 Vox，或重启电脑后再试一次。"
LangString installFailed ${LANG_ENGLISH} "Setup didn't finish: $0$\r$\n$\r$\nRun the installer again."
LangString installFailed ${LANG_TRADCHINESE} "安裝沒有完成：$0$\r$\n$\r$\n請再執行一次安裝程式。"
LangString installFailed ${LANG_SIMPCHINESE} "安装没有完成：$0$\r$\n$\r$\n请再运行一次安装程序。"
LangString lockFailed ${LANG_ENGLISH} "couldn't check whether another copy of Setup is running."
LangString lockFailed ${LANG_TRADCHINESE} "無法確認有沒有另一個安裝程式正在執行。"
LangString lockFailed ${LANG_SIMPCHINESE} "无法确认有没有另一个安装程序正在运行。"
LangString writeFailed ${LANG_ENGLISH} "some files couldn't be written."
LangString writeFailed ${LANG_TRADCHINESE} "有檔案寫不進去。"
LangString writeFailed ${LANG_SIMPCHINESE} "有文件写不进去。"
LangString fileMissing ${LANG_ENGLISH} "$1 is missing."
LangString fileMissing ${LANG_TRADCHINESE} "少了 $1。"
LangString fileMissing ${LANG_SIMPCHINESE} "少了 $1。"
LangString stagingBusy ${LANG_ENGLISH} "the new version couldn't be put in place."
LangString stagingBusy ${LANG_TRADCHINESE} "新版放不進安裝資料夾。"
LangString stagingBusy ${LANG_SIMPCHINESE} "新版放不进安装文件夹。"
LangString launcherBusy ${LANG_ENGLISH} "${APP_EXE} is in use."
LangString launcherBusy ${LANG_TRADCHINESE} "${APP_EXE} 正在被使用。"
LangString launcherBusy ${LANG_SIMPCHINESE} "${APP_EXE} 正在被使用。"
LangString swapPending ${LANG_ENGLISH} "Vox's files are in use. The new version will be switched in the next time you open Vox."
LangString swapPending ${LANG_TRADCHINESE} "Vox 的檔案正在被使用，新版會在下次開 Vox 時換上。"
LangString swapPending ${LANG_SIMPCHINESE} "Vox 的文件正在被使用，新版会在下次打开 Vox 时换上。"
LangString removeData ${LANG_ENGLISH} "Also delete your Vox favorites, playlists, play history, sign-ins and karaoke cache?$\r$\n$\r$\nChoose No to keep them for when you install Vox again."
LangString removeData ${LANG_TRADCHINESE} "要一併刪除 Vox 的收藏、歌單、播放紀錄、登入資料和伴唱快取嗎？$\r$\n$\r$\n選「否」會保留，之後重新安裝可以接續使用。"
LangString removeData ${LANG_SIMPCHINESE} "要同时删除 Vox 的收藏、歌单、播放记录、登录信息和伴唱缓存吗？$\r$\n$\r$\n选“否”会保留，以后重新安装可以继续使用。"

VIProductVersion "${VERSION_NUMBERS}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileDescription" "${APP_NAME} Setup"
VIAddVersionKey /LANG=${LANG_ENGLISH} "LegalCopyright" "GPL-3.0"

!include /CHARSET=UTF8 "${FILES_NSH}"

!macro removeLegacyLayout
  RMDir /r "$INSTDIR\ui"
  RMDir /r "$INSTDIR\models"
  Delete "$INSTDIR\vox-separate.exe"
  Delete "$INSTDIR\onnxruntime.dll"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.txt"
!macroend

!macro pickLanguage
  System::Call 'kernel32::GetUserDefaultUILanguage() i.r0'
  IntOp $1 $0 & 0x3FF
  IntOp $2 $0 >> 10
  ${If} $1 = 0x04
    ${If} $2 = 2
    ${OrIf} $2 = 4
      StrCpy $LANGUAGE ${LANG_SIMPCHINESE}
    ${Else}
      StrCpy $LANGUAGE ${LANG_TRADCHINESE}
    ${EndIf}
  ${Else}
    StrCpy $LANGUAGE ${LANG_ENGLISH}
  ${EndIf}
!macroend

!macro closeApp PREFIX
  Function ${PREFIX}closeApp
    FindWindow $0 "${WINDOW_CLASS}"
    ${If} $0 <> 0
    ${AndIf} $updating != 1
      MessageBox MB_OKCANCEL|MB_ICONINFORMATION "$(appRunning)" /SD IDOK IDOK +2
      Quit
      SendMessage $0 ${WM_CLOSE} 0 0
    ${EndIf}
    StrCpy $3 0
    StrCpy $4 0
    ${Do}
      System::Call 'kernel32::OpenMutexW(i 0x00100000, i 0, w "${INSTANCE_MUTEX}") p.r1'
      ${If} $1 P= 0
        ${Break}
      ${EndIf}
      System::Call 'kernel32::CloseHandle(p r1)'
      IntOp $3 $3 + 1
      ${If} $3 > ${CLOSE_POLLS}
        ${If} $4 = 0
          MessageBox MB_OKCANCEL|MB_ICONEXCLAMATION "$(appHung)" /SD IDOK IDOK +2
          Quit
          InitPluginsDir
          File "/oname=$PLUGINSDIR\launcher.exe" "${LAUNCHER}"
          ExecWait '"$PLUGINSDIR\launcher.exe" --end "$INSTDIR"'
          StrCpy $4 1
        ${Else}
          MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(appStuck)" /SD IDCANCEL IDRETRY +2
          Quit
        ${EndIf}
        StrCpy $3 0
      ${EndIf}
      Sleep ${CLOSE_POLL_MS}
    ${Loop}
  FunctionEnd
!macroend
!insertmacro closeApp ""
!insertmacro closeApp "un."

Function .onInit
  !insertmacro pickLanguage
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "--updated" $R1
  ${IfNot} ${Errors}
    StrCpy $updating 1
  ${EndIf}
FunctionEnd

Function un.onInit
  !insertmacro pickLanguage
FunctionEnd

Function skipWhenUpdating
  ${If} $updating = 1
    Abort
  ${EndIf}
FunctionEnd

Function appendAppFolder
  ${GetFileName} $INSTDIR $0
  ${If} $0 != "${APP_NAME}"
    StrCpy $INSTDIR "$INSTDIR\${APP_NAME}"
  ${EndIf}
FunctionEnd

Function fail
  SetOutPath "$INSTDIR"
  RMDir /r "$INSTDIR\${PARTIAL_DIR}"
  Delete "$INSTDIR\${APP_EXE}.new"
  ${If} ${FileExists} "$LOCALAPPDATA\${APP_NAME}\update\attempted"
    FileOpen $1 "$LOCALAPPDATA\${APP_NAME}\update\failed" w
    FileClose $1
  ${EndIf}
  MessageBox MB_OK|MB_ICONSTOP "$(installFailed)" /SD IDOK
  SetErrorLevel 2
  Quit
FunctionEnd

Section
  System::Call 'kernel32::CreateMutexW(p 0, i 0, w "${INSTALL_MUTEX}") p.r0'
  ${If} $0 P= 0
    StrCpy $0 "$(lockFailed)"
    Call fail
  ${EndIf}
  System::Call 'kernel32::WaitForSingleObject(p r0, i -1)'
  Call closeApp
  RMDir /r "$INSTDIR\${PARTIAL_DIR}"
  ClearErrors
  SetOutPath "$INSTDIR\${PARTIAL_DIR}"
  File /r "${PAYLOAD}\*.*"
  ${If} ${Errors}
    StrCpy $0 "$(writeFailed)"
    Call fail
  ${EndIf}
  !insertmacro findMissingFiles "$INSTDIR\${PARTIAL_DIR}"
  ${If} $1 != ""
    StrCpy $0 "$(fileMissing)"
    Call fail
  ${EndIf}

  SetOutPath "$INSTDIR"
  RMDir /r "$INSTDIR\${NEXT_DIR}"
  ClearErrors
  Rename "$INSTDIR\${PARTIAL_DIR}" "$INSTDIR\${NEXT_DIR}"
  ${If} ${Errors}
    StrCpy $0 "$(stagingBusy)"
    Call fail
  ${EndIf}
  ClearErrors
  File "/oname=$INSTDIR\${APP_EXE}.new" "${LAUNCHER}"
  ${If} ${Errors}
    StrCpy $0 "$(writeFailed)"
    Call fail
  ${EndIf}
  System::Call 'kernel32::MoveFileExW(w "$INSTDIR\${APP_EXE}.new", w "$INSTDIR\${APP_EXE}", i 9) i.r2'
  ${If} $2 = 0
    StrCpy $0 "$(launcherBusy)"
    Call fail
  ${EndIf}
  !insertmacro removeLegacyLayout
  ExecWait '"$INSTDIR\${APP_EXE}" --apply' $2
  ${If} $2 <> 0
    MessageBox MB_OK|MB_ICONINFORMATION "$(swapPending)" /SD IDOK
  ${EndIf}
  WriteUninstaller "$INSTDIR\${UNINSTALLER}"

  WriteRegStr HKCU "${LINK_KEY}" "" "URL:${APP_NAME}"
  WriteRegStr HKCU "${LINK_KEY}" "URL Protocol" ""
  WriteRegStr HKCU "${LINK_KEY}\DefaultIcon" "" '"$INSTDIR\${APP_EXE}",0'
  WriteRegStr HKCU "${LINK_KEY}\shell\open\command" "" '"$INSTDIR\${APP_EXE}" "%1"'

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" '"$INSTDIR\${APP_EXE}",0'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\${UNINSTALLER}"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\${UNINSTALLER}" /S'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" $0

  CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'

  ${If} $updating = 1
    Exec '"$INSTDIR\${APP_EXE}"'
    SetAutoClose true
  ${EndIf}
SectionEnd

Section "Uninstall"
  Call un.closeApp
  RMDir /r "$INSTDIR\${CURRENT_DIR}"
  RMDir /r "$INSTDIR\${NEXT_DIR}"
  RMDir /r "$INSTDIR\${PARTIAL_DIR}"
  RMDir /r "$INSTDIR\${OLD_DIR}"
  !insertmacro removeLegacyLayout
  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\${APP_EXE}.new"
  Delete "$INSTDIR\${UNINSTALLER}"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP_NAME}.lnk"
  Delete "$DESKTOP\${APP_NAME}.lnk"
  DeleteRegKey HKCU "${LINK_KEY}"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "$(removeData)" /SD IDNO IDNO keepData
  RMDir /r "$LOCALAPPDATA\${APP_NAME}"
  keepData:
SectionEnd
