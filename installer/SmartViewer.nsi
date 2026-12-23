; Smart Viewer installer (per-user, no admin rights needed)
Unicode true
ManifestDPIAware true
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define APPNAME     "Smart Viewer"
!define APPVER      "2.1.1"
!define EXE         "SmartViewer.exe"
!define PROGID      "SmartViewer.Image"
!define SESSID      "SmartViewer.Session"
!define VIDID       "SmartViewer.Video"
!define VECID       "SmartViewer.Vector"
!define MODID       "SmartViewer.Model"
!define UNINSTKEY   "Software\Microsoft\Windows\CurrentVersion\Uninstall\SmartViewer"
!define APPKEY      "Software\SmartViewer"

Name "${APPNAME}"
OutFile "SmartViewer_Setup_${APPVER}.exe"
InstallDir "$LOCALAPPDATA\Programs\Smart Viewer"
InstallDirRegKey HKCU "${APPKEY}" "InstallDir"
BrandingText "${APPNAME} ${APPVER}"
VIProductVersion "2.1.1.0"
VIAddVersionKey /LANG=1042 "ProductName" "${APPNAME}"
VIAddVersionKey /LANG=1042 "FileDescription" "${APPNAME} 설치 프로그램"
VIAddVersionKey /LANG=1042 "FileVersion" "${APPVER}"
VIAddVersionKey /LANG=1042 "ProductVersion" "${APPVER}"
VIAddVersionKey /LANG=1042 "LegalCopyright" "Smart Viewer"

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "WinMessages.nsh"

!define MUI_ICON   "SmartViewer.ico"
!define MUI_UNICON "SmartViewer.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "header.bmp"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "Smart Viewer 설치"
!define MUI_WELCOMEPAGE_TEXT "프레임 없는 투명 이미지 뷰어 Smart Viewer를 설치합니다.$\r$\n$\r$\n• 여러 이미지를 한 번에 모아 보기 · 자동 정렬$\r$\n• 드래그로 이미지 추가 · 자유로운 위치 이동$\r$\n• Ctrl+휠 전체 함께 확대/축소 · Shift+휠 버튼 드래그 전체 이동$\r$\n• 항상 위에 표시 · 크기 변경 · 90°/180° 회전$\r$\n• ←/→ 같은 폴더 이미지 넘겨 보기 · Shift+F 전체 화면$\r$\n• PNG / JPG / BMP / TIFF / GIF / ICO 형식 변환$\r$\n• 압축률 조절로 용량 줄이기 (용량·화질 미리보기)$\r$\n• MP4 · MOV · WMV · AVI 동영상 보기$\r$\n• AI(일러스트레이터) · PDF 보기 — 확대해도 선명$\r$\n• 보기 상태(세션) 저장 후 다시 불러오기$\r$\n$\r$\n관리자 권한 없이 현재 사용자에게 설치됩니다."
!insertmacro MUI_PAGE_WELCOME
Page custom AssocPageCreate AssocPageLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_TITLE "설치가 완료되었습니다"
!define MUI_FINISHPAGE_TEXT "이미지 파일을 더블클릭하거나, 여러 장을 선택한 뒤 Enter 키(또는 오른쪽 클릭 → 보내기 → Smart Viewer)를 누르면 한 번에 모아 볼 수 있습니다.$\r$\n$\r$\n이미지 위에서 마우스 오른쪽 버튼을 누르면 모든 옵션이 나타납니다. 시작 메뉴의 'Smart Viewer 사용설명서'에서 자세한 사용법을 볼 수 있습니다."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Smart Viewer 실행"
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Windows 기본 앱 설정 열기 (기본 뷰어로 최종 확정)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION OpenDefaultApps
!define MUI_PAGE_CUSTOMFUNCTION_SHOW FinishShow
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Korean"

; ------------------------------------------------------------------ page state
Var Dlg
Var BoldFont
Var cJPG
Var cPNG
Var cBMP
Var cGIF
Var cTIF
Var cWEBP
Var cICO
Var cHEIC
Var cAVIF
Var cMP4
Var cMOV
Var cWMV
Var cAI
Var cPDF
Var c3D
Var rYes
Var rNo
Var cCtx
Var cSendTo
Var cDesk
Var cPaste
Var sJPG
Var sPNG
Var sBMP
Var sGIF
Var sTIF
Var sWEBP
Var sICO
Var sHEIC
Var sAVIF
Var sMP4
Var sMOV
Var sWMV
Var sAI
Var sPDF
Var s3D
Var sDefault
Var sCtx
Var sSendTo
Var sDesk
Var sPaste

Function .onInit
  StrCpy $sJPG ${BST_CHECKED}
  StrCpy $sPNG ${BST_CHECKED}
  StrCpy $sBMP ${BST_CHECKED}
  StrCpy $sGIF ${BST_CHECKED}
  StrCpy $sTIF ${BST_CHECKED}
  StrCpy $sWEBP ${BST_CHECKED}
  StrCpy $sICO ${BST_CHECKED}
  StrCpy $sHEIC ${BST_CHECKED}
  StrCpy $sAVIF ${BST_CHECKED}
  StrCpy $sMP4 ${BST_UNCHECKED}
  StrCpy $sMOV ${BST_UNCHECKED}
  StrCpy $sWMV ${BST_UNCHECKED}
  StrCpy $sAI ${BST_UNCHECKED}
  StrCpy $sPDF ${BST_UNCHECKED}
  StrCpy $s3D ${BST_UNCHECKED}
  StrCpy $sDefault 1
  StrCpy $sCtx ${BST_CHECKED}
  StrCpy $sSendTo ${BST_CHECKED}
  StrCpy $sDesk ${BST_CHECKED}
  StrCpy $sPaste ${BST_CHECKED}
FunctionEnd

!macro MkCheck VAR STATE LABEL X Y W
  ${NSD_CreateCheckbox} ${X} ${Y} ${W} 11u "${LABEL}"
  Pop ${VAR}
  ${If} ${STATE} == ${BST_CHECKED}
    ${NSD_Check} ${VAR}
  ${EndIf}
!macroend

Function AssocPageCreate
  !insertmacro MUI_HEADER_TEXT "이미지 형식 · 기본 뷰어 설정" "Smart Viewer로 열 이미지 형식을 고르고, 기본 이미지 뷰어로 사용할지 선택하세요."
  nsDialogs::Create 1018
  Pop $Dlg
  ${If} $Dlg == error
    Abort
  ${EndIf}
  CreateFont $BoldFont "$(^Font)" "$(^FontSize)" 700

  ${NSD_CreateLabel} 0u 0u 100% 10u "Smart Viewer로 열 이미지 형식"
  Pop $0
  SendMessage $0 ${WM_SETFONT} $BoldFont 1

  !insertmacro MkCheck $cJPG  $sJPG  "JPG · JPEG · JFIF" 6u 12u 96u
  !insertmacro MkCheck $cPNG  $sPNG  "PNG"               104u 12u 90u
  !insertmacro MkCheck $cBMP  $sBMP  "BMP"               198u 12u 90u
  !insertmacro MkCheck $cGIF  $sGIF  "GIF"               6u 23u 96u
  !insertmacro MkCheck $cTIF  $sTIF  "TIFF"              104u 23u 90u
  !insertmacro MkCheck $cWEBP $sWEBP "WEBP"              198u 23u 90u
  !insertmacro MkCheck $cICO  $sICO  "ICO"               6u 34u 96u
  !insertmacro MkCheck $cHEIC $sHEIC "HEIC · HEIF"       104u 34u 90u
  !insertmacro MkCheck $cAVIF $sAVIF "AVIF"              198u 34u 90u
  !insertmacro MkCheck $cMP4  $sMP4  "동영상 MP4 · M4V"  6u 45u 96u
  !insertmacro MkCheck $cMOV  $sMOV  "동영상 MOV"        104u 45u 90u
  !insertmacro MkCheck $cWMV  $sWMV  "동영상 WMV · AVI"  198u 45u 96u
  !insertmacro MkCheck $cAI   $sAI   "AI (일러스트레이터)" 6u 56u 96u
  !insertmacro MkCheck $cPDF  $sPDF  "PDF"               104u 56u 90u
  !insertmacro MkCheck $c3D   $s3D   "3D 파일 (MAX·FBX 등)" 198u 56u 100u

  ${NSD_CreateLabel} 0u 69u 100% 10u "Smart Viewer를 기본 뷰어로 사용할까요? (선택한 형식)"
  Pop $0
  SendMessage $0 ${WM_SETFONT} $BoldFont 1
  ${NSD_CreateRadioButton} 6u 80u 100% 11u "예 — 선택한 형식을 더블클릭하면 Smart Viewer로 열기 (권장)"
  Pop $rYes
  ${NSD_AddStyle} $rYes ${WS_GROUP}
  ${NSD_CreateRadioButton} 6u 91u 100% 11u "아니요 — '연결 프로그램' 목록에만 추가"
  Pop $rNo
  ${If} $sDefault == 1
    ${NSD_Check} $rYes
  ${Else}
    ${NSD_Check} $rNo
  ${EndIf}

  ${NSD_CreateLabel} 0u 104u 100% 10u "추가 옵션"
  Pop $0
  SendMessage $0 ${WM_SETFONT} $BoldFont 1
  !insertmacro MkCheck $cCtx    $sCtx    "탐색기 오른쪽 클릭 메뉴에 'Smart Viewer로 보기' 추가" 6u 115u 190u
  !insertmacro MkCheck $cPaste  $sPaste  "붙여넣기 Ctrl+Shift+Alt+V"                    200u 115u 100u
  !insertmacro MkCheck $cSendTo $sSendTo "'보내기' 메뉴에 추가 (여러 장 한 번에 모아 보기)"   6u 126u 190u
  !insertmacro MkCheck $cDesk   $sDesk   "바탕 화면 바로 가기"                          200u 126u 96u
  ${NSD_AddStyle} $cCtx ${WS_GROUP}

  nsDialogs::Show
  ${If} $BoldFont != ""
    System::Call 'gdi32::DeleteObject(p $BoldFont)'
  ${EndIf}
FunctionEnd

Function AssocPageLeave
  ${NSD_GetState} $cJPG  $sJPG
  ${NSD_GetState} $cPNG  $sPNG
  ${NSD_GetState} $cBMP  $sBMP
  ${NSD_GetState} $cGIF  $sGIF
  ${NSD_GetState} $cTIF  $sTIF
  ${NSD_GetState} $cWEBP $sWEBP
  ${NSD_GetState} $cICO  $sICO
  ${NSD_GetState} $cHEIC $sHEIC
  ${NSD_GetState} $cAVIF $sAVIF
  ${NSD_GetState} $cMP4  $sMP4
  ${NSD_GetState} $cMOV  $sMOV
  ${NSD_GetState} $cWMV  $sWMV
  ${NSD_GetState} $cAI   $sAI
  ${NSD_GetState} $cPDF  $sPDF
  ${NSD_GetState} $c3D   $s3D
  ${NSD_GetState} $cCtx    $sCtx
  ${NSD_GetState} $cSendTo $sSendTo
  ${NSD_GetState} $cDesk   $sDesk
  ${NSD_GetState} $cPaste  $sPaste
  ${NSD_GetState} $rYes $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $sDefault 1
  ${Else}
    StrCpy $sDefault 0
  ${EndIf}
FunctionEnd

Function FinishShow
  ${If} $sDefault != 1
    ${NSD_Uncheck} $mui.FinishPage.ShowReadme
  ${EndIf}
FunctionEnd

Function OpenDefaultApps
  ; Windows 10/11: the final default-app choice must be confirmed by the user in Settings.
  ExecShell "open" "ms-settings:defaultapps?registeredAppUser=Smart%20Viewer"
FunctionEnd

; ------------------------------------------------------------------ registration helpers
; Each extension gets its own ProgID ("SmartViewer.fbx") so Explorer shows "FBX 파일" in the Type column
; instead of one shared "Smart Viewer 3D 파일" for every format.
; $R0 = extension (".fbx"), $R5 = type name ("FBX 파일"), $R7 = 1 may become the default program, 0 never
Function RegisterExt
  StrCpy $R4 "SmartViewer$R0"
  WriteRegStr HKCU "Software\Classes\$R4" "" "$R5"
  WriteRegStr HKCU "Software\Classes\$R4" "FriendlyTypeName" "$R5"
  WriteRegStr HKCU "Software\Classes\$R4\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\$R4\shell" "" "open"
  WriteRegStr HKCU "Software\Classes\$R4\shell\open" "" "Smart Viewer로 열기"
  WriteRegStr HKCU "Software\Classes\$R4\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  ; earlier versions used shared ProgIDs
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${PROGID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${VIDID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${VECID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${MODID}"
  WriteRegStr HKCU "Software\Classes\$R0\OpenWithProgids" "$R4" ""
  WriteRegStr HKCU "Software\Classes\Applications\${EXE}\SupportedTypes" "$R0" ""
  ${If} $R7 == 1
    WriteRegStr HKCU "${APPKEY}\Capabilities\FileAssociations" "$R0" "$R4"
    ReadRegStr $R1 HKCU "Software\Classes\$R0" ""
    StrCpy $R2 $R1 11
    ${If} $sDefault == 1
      ${If} $R2 != "SmartViewer"
        WriteRegStr HKCU "${APPKEY}\Backup" "$R0" "$R1"
      ${EndIf}
      WriteRegStr HKCU "Software\Classes\$R0" "" "$R4"
    ${ElseIf} $R2 == "SmartViewer"
      WriteRegStr HKCU "Software\Classes\$R0" "" "$R4"
    ${EndIf}
  ${EndIf}
FunctionEnd

!macro RegAs EXT NAME CANDEFAULT
  StrCpy $R0 "${EXT}"
  StrCpy $R5 "${NAME} 파일"
  StrCpy $R7 ${CANDEFAULT}
  Call RegisterExt
!macroend

!macro RegCtx EXT LABEL
  ${If} $sCtx == ${BST_CHECKED}
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\SmartViewer" "" "${LABEL}"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\SmartViewer" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\SmartViewer\command" "" '"$INSTDIR\${EXE}" "%1"'
  ${EndIf}
!macroend

; $R0 = extension
Function un.UnregisterExt
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${PROGID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${VIDID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${VECID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "${MODID}"
  DeleteRegValue HKCU "Software\Classes\$R0\OpenWithProgids" "SmartViewer$R0"
  DeleteRegKey HKCU "Software\Classes\SmartViewer$R0"
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\$R0\shell\SmartViewer"
  DeleteRegKey /ifempty HKCU "Software\Classes\$R0\OpenWithProgids"
  ReadRegStr $R1 HKCU "Software\Classes\$R0" ""
  ${If} $R1 == "${PROGID}"
  ${OrIf} $R1 == "${VIDID}"
  ${OrIf} $R1 == "${VECID}"
  ${OrIf} $R1 == "${MODID}"
  ${OrIf} $R1 == "SmartViewer$R0"
    ReadRegStr $R2 HKCU "${APPKEY}\Backup" "$R0"
    ${If} $R2 != ""
      WriteRegStr HKCU "Software\Classes\$R0" "" "$R2"
    ${Else}
      DeleteRegValue HKCU "Software\Classes\$R0" ""
    ${EndIf}
  ${EndIf}
  DeleteRegKey /ifempty HKCU "Software\Classes\$R0"
FunctionEnd

!macro UnReg EXT
  StrCpy $R0 "${EXT}"
  Call un.UnregisterExt
!macroend

!macro CloseRunningApp
  FindWindow $0 "SmartViewerHostWnd"
  ${If} $0 <> 0
    SendMessage $0 ${WM_CLOSE} 0 0 /TIMEOUT=3000
    Sleep 700
  ${EndIf}
  nsExec::Exec 'taskkill /f /im ${EXE}'
  Pop $0
!macroend

; ------------------------------------------------------------------ install
Section "Install"
  SetShellVarContext current
  !insertmacro CloseRunningApp
  SetOutPath "$INSTDIR"
  File "SmartViewer.exe"
  File "SmartViewer.ico"
  File "SmartViewer_사용설명서.pdf"
  File "pdfium.dll"
  SetOutPath "$INSTDIR\licenses"
  File /r "licenses\*.*"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; ProgIDs
  DeleteRegValue HKCU "Software\Classes\${PROGID}" ""
  DeleteRegValue HKCU "Software\Classes\${PROGID}" "FriendlyTypeName"
  WriteRegStr HKCU "Software\Classes\${PROGID}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\${PROGID}\shell" "" "open"
  WriteRegStr HKCU "Software\Classes\${PROGID}\shell\open" "" "Smart Viewer로 열기"
  WriteRegStr HKCU "Software\Classes\${PROGID}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'

  DeleteRegValue HKCU "Software\Classes\${VECID}" ""
  DeleteRegValue HKCU "Software\Classes\${VECID}" "FriendlyTypeName"
  WriteRegStr HKCU "Software\Classes\${VECID}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\${VECID}\shell" "" "open"
  WriteRegStr HKCU "Software\Classes\${VECID}\shell\open" "" "Smart Viewer로 열기"
  WriteRegStr HKCU "Software\Classes\${VECID}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'

  DeleteRegValue HKCU "Software\Classes\${MODID}" ""
  DeleteRegValue HKCU "Software\Classes\${MODID}" "FriendlyTypeName"
  WriteRegStr HKCU "Software\Classes\${MODID}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\${MODID}\shell" "" "open"
  WriteRegStr HKCU "Software\Classes\${MODID}\shell\open" "" "Smart Viewer로 열기"
  WriteRegStr HKCU "Software\Classes\${MODID}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'

  DeleteRegValue HKCU "Software\Classes\${VIDID}" ""
  DeleteRegValue HKCU "Software\Classes\${VIDID}" "FriendlyTypeName"
  WriteRegStr HKCU "Software\Classes\${VIDID}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\${VIDID}\shell" "" "open"
  WriteRegStr HKCU "Software\Classes\${VIDID}\shell\open" "" "Smart Viewer로 열기"
  WriteRegStr HKCU "Software\Classes\${VIDID}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'

  WriteRegStr HKCU "Software\Classes\${SESSID}" "" "Smart Viewer 세션"
  WriteRegStr HKCU "Software\Classes\${SESSID}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\${SESSID}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  WriteRegStr HKCU "Software\Classes\.svs" "" "${SESSID}"

  WriteRegStr HKCU "Software\Classes\Applications\${EXE}" "FriendlyAppName" "${APPNAME}"
  WriteRegStr HKCU "Software\Classes\Applications\${EXE}\DefaultIcon" "" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\Classes\Applications\${EXE}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'

  ; Default Programs capabilities
  WriteRegStr HKCU "${APPKEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${APPKEY}\Capabilities" "ApplicationName" "${APPNAME}"
  WriteRegStr HKCU "${APPKEY}\Capabilities" "ApplicationDescription" "프레임 없는 투명 이미지 뷰어 — 여러 이미지 모아 보기, 회전, 형식 변환, 세션 저장"
  WriteRegStr HKCU "${APPKEY}\Capabilities" "ApplicationIcon" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "Software\RegisteredApplications" "${APPNAME}" "${APPKEY}\Capabilities"

  ${If} $sJPG == ${BST_CHECKED}
    !insertmacro RegAs ".jpg" "JPG" 1
    !insertmacro RegAs ".jpeg" "JPEG" 1
    !insertmacro RegAs ".jpe" "JPE" 1
    !insertmacro RegAs ".jfif" "JFIF" 1
  ${EndIf}
  ${If} $sPNG == ${BST_CHECKED}
    !insertmacro RegAs ".png" "PNG" 1
  ${EndIf}
  ${If} $sBMP == ${BST_CHECKED}
    !insertmacro RegAs ".bmp" "BMP" 1
    !insertmacro RegAs ".dib" "DIB" 1
  ${EndIf}
  ${If} $sGIF == ${BST_CHECKED}
    !insertmacro RegAs ".gif" "GIF" 1
  ${EndIf}
  ${If} $sTIF == ${BST_CHECKED}
    !insertmacro RegAs ".tif" "TIF" 1
    !insertmacro RegAs ".tiff" "TIFF" 1
  ${EndIf}
  ${If} $sWEBP == ${BST_CHECKED}
    !insertmacro RegAs ".webp" "WEBP" 1
  ${EndIf}
  ${If} $sICO == ${BST_CHECKED}
    !insertmacro RegAs ".ico" "ICO" 1
  ${EndIf}
  ${If} $sHEIC == ${BST_CHECKED}
    !insertmacro RegAs ".heic" "HEIC" 1
    !insertmacro RegAs ".heif" "HEIF" 1
  ${EndIf}
  ${If} $sAVIF == ${BST_CHECKED}
    !insertmacro RegAs ".avif" "AVIF" 1
  ${EndIf}
  ${If} $sMP4 == ${BST_CHECKED}
    !insertmacro RegAs ".mp4" "MP4" 1
    !insertmacro RegAs ".m4v" "M4V" 1
  ${EndIf}
  ${If} $sMOV == ${BST_CHECKED}
    !insertmacro RegAs ".mov" "MOV" 1
  ${EndIf}
  ${If} $sWMV == ${BST_CHECKED}
    !insertmacro RegAs ".wmv" "WMV" 1
    !insertmacro RegAs ".avi" "AVI" 1
  ${EndIf}
  ${If} $sAI == ${BST_CHECKED}
    !insertmacro RegAs ".ai" "AI" 1
  ${EndIf}
  ${If} $sPDF == ${BST_CHECKED}
    !insertmacro RegAs ".pdf" "PDF" 1
  ${EndIf}
  ${If} $s3D == ${BST_CHECKED}
    !insertmacro RegAs ".max" "MAX" 0
    !insertmacro RegCtx ".max" "Smart Viewer로 미리보기"
    !insertmacro RegAs ".blend" "BLEND" 0
    !insertmacro RegCtx ".blend" "Smart Viewer로 미리보기"
    !insertmacro RegAs ".skp" "SKP" 0
    !insertmacro RegCtx ".skp" "Smart Viewer로 미리보기"
    !insertmacro RegAs ".fbx" "FBX" 1
    !insertmacro RegCtx ".fbx" "Smart Viewer로 보기"
    !insertmacro RegAs ".obj" "OBJ" 1
    !insertmacro RegCtx ".obj" "Smart Viewer로 보기"
    !insertmacro RegAs ".gltf" "GLTF" 1
    !insertmacro RegCtx ".gltf" "Smart Viewer로 보기"
    !insertmacro RegAs ".glb" "GLB" 1
    !insertmacro RegCtx ".glb" "Smart Viewer로 보기"
    !insertmacro RegAs ".stl" "STL" 1
    !insertmacro RegCtx ".stl" "Smart Viewer로 보기"
  ${EndIf}

  ; Explorer context menu for every image type
  ${If} $sCtx == ${BST_CHECKED}
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\image\shell\SmartViewer" "" "Smart Viewer로 보기"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\image\shell\SmartViewer" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\image\shell\SmartViewer\command" "" '"$INSTDIR\${EXE}" "%1"'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\video\shell\SmartViewer" "" "Smart Viewer로 보기"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\video\shell\SmartViewer" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\video\shell\SmartViewer\command" "" '"$INSTDIR\${EXE}" "%1"'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.ai\shell\SmartViewer" "" "Smart Viewer로 보기"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.ai\shell\SmartViewer" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.ai\shell\SmartViewer\command" "" '"$INSTDIR\${EXE}" "%1"'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\SmartViewer" "" "Smart Viewer로 보기"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\SmartViewer" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\SmartViewer\command" "" '"$INSTDIR\${EXE}" "%1"'
    WriteRegStr HKCU "Software\Classes\Directory\Background\shell\SmartViewerPaste" "" "Smart Viewer로 클립보드 이미지 붙여넣기"
    WriteRegStr HKCU "Software\Classes\Directory\Background\shell\SmartViewerPaste" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\Directory\Background\shell\SmartViewerPaste\command" "" '"$INSTDIR\${EXE}" /paste'
    WriteRegStr HKCU "Software\Classes\Directory\shell\SmartViewer" "" "Smart Viewer로 폴더 이미지 모아 보기"
    WriteRegStr HKCU "Software\Classes\Directory\shell\SmartViewer" "Icon" '"$INSTDIR\${EXE}",0'
    WriteRegStr HKCU "Software\Classes\Directory\shell\SmartViewer\command" "" '"$INSTDIR\${EXE}" "%1"'
  ${EndIf}

  ; Shortcuts
  CreateShortCut "$SMPROGRAMS\Smart Viewer.lnk" "$INSTDIR\${EXE}" "" "$INSTDIR\${EXE}" 0
  CreateShortCut "$SMPROGRAMS\Smart Viewer 사용설명서.lnk" "$INSTDIR\SmartViewer_사용설명서.pdf"
  ; a Start-menu shortcut key works even when Smart Viewer is not running: Windows starts "SmartViewer.exe /paste"
  Delete "$SMPROGRAMS\Smart Viewer 붙여넣기.lnk"
  ${If} $sPaste == ${BST_CHECKED}
    CreateShortCut "$SMPROGRAMS\Smart Viewer 붙여넣기.lnk" "$INSTDIR\${EXE}" "/paste" "$INSTDIR\${EXE}" 0 SW_SHOWNORMAL "ALT|CONTROL|SHIFT|V" "클립보드 이미지를 Smart Viewer로 띄웁니다 (Ctrl+Shift+Alt+V)"
  ${EndIf}
  ${If} $sSendTo == ${BST_CHECKED}
    CreateShortCut "$SENDTO\Smart Viewer.lnk" "$INSTDIR\${EXE}" "" "$INSTDIR\${EXE}" 0
  ${EndIf}
  ${If} $sDesk == ${BST_CHECKED}
    CreateShortCut "$DESKTOP\Smart Viewer.lnk" "$INSTDIR\${EXE}" "" "$INSTDIR\${EXE}" 0
  ${EndIf}

  ; Add/Remove programs
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APPNAME}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${APPVER}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "Smart Viewer"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" '"$INSTDIR\${EXE}",0'
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "EstimatedSize" 600

  ; refresh Explorer associations
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

; ------------------------------------------------------------------ uninstall
Section "Uninstall"
  SetShellVarContext current
  !insertmacro CloseRunningApp

  !insertmacro UnReg ".jpg"
  !insertmacro UnReg ".jpeg"
  !insertmacro UnReg ".jpe"
  !insertmacro UnReg ".jfif"
  !insertmacro UnReg ".png"
  !insertmacro UnReg ".bmp"
  !insertmacro UnReg ".dib"
  !insertmacro UnReg ".gif"
  !insertmacro UnReg ".tif"
  !insertmacro UnReg ".tiff"
  !insertmacro UnReg ".webp"
  !insertmacro UnReg ".ico"
  !insertmacro UnReg ".heic"
  !insertmacro UnReg ".heif"
  !insertmacro UnReg ".avif"
  !insertmacro UnReg ".mp4"
  !insertmacro UnReg ".m4v"
  !insertmacro UnReg ".mov"
  !insertmacro UnReg ".wmv"
  !insertmacro UnReg ".avi"
  !insertmacro UnReg ".ai"
  !insertmacro UnReg ".pdf"
  !insertmacro UnReg ".max"
  !insertmacro UnReg ".blend"
  !insertmacro UnReg ".skp"
  !insertmacro UnReg ".fbx"
  !insertmacro UnReg ".obj"
  !insertmacro UnReg ".gltf"
  !insertmacro UnReg ".glb"
  !insertmacro UnReg ".stl"

  ReadRegStr $0 HKCU "Software\Classes\.svs" ""
  ${If} $0 == "${SESSID}"
    DeleteRegKey HKCU "Software\Classes\.svs"
  ${EndIf}
  DeleteRegKey HKCU "Software\Classes\${PROGID}"
  DeleteRegKey HKCU "Software\Classes\${SESSID}"
  DeleteRegKey HKCU "Software\Classes\${VIDID}"
  DeleteRegKey HKCU "Software\Classes\${VECID}"
  DeleteRegKey HKCU "Software\Classes\${MODID}"
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\.ai\shell\SmartViewer"
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\SmartViewer"
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\video\shell\SmartViewer"
  DeleteRegKey HKCU "Software\Classes\Applications\${EXE}"
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\image\shell\SmartViewer"
  DeleteRegKey HKCU "Software\Classes\Directory\shell\SmartViewer"
  DeleteRegKey HKCU "Software\Classes\Directory\Background\shell\SmartViewerPaste"
  DeleteRegValue HKCU "Software\RegisteredApplications" "${APPNAME}"
  DeleteRegKey HKCU "${APPKEY}"
  DeleteRegKey HKCU "${UNINSTKEY}"

  Delete "$SMPROGRAMS\Smart Viewer.lnk"
  Delete "$SMPROGRAMS\Smart Viewer 사용설명서.lnk"
  Delete "$SMPROGRAMS\Smart Viewer 붙여넣기.lnk"
  Delete "$INSTDIR\SmartViewer_사용설명서.pdf"
  Delete "$INSTDIR\pdfium.dll"
  RMDir /r "$INSTDIR\licenses"
  Delete "$SENDTO\Smart Viewer.lnk"
  Delete "$DESKTOP\Smart Viewer.lnk"
  Delete "$INSTDIR\${EXE}"
  Delete "$INSTDIR\SmartViewer.ico"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"

  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "저장된 세션과 설정(%APPDATA%\SmartViewer)도 삭제할까요?" IDNO +2
    RMDir /r "$APPDATA\SmartViewer"

  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd
