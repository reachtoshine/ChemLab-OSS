Unicode true
RequestExecutionLevel user
SetCompressor /SOLID zlib
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"
!include "WordFunc.nsh"
!include "FileFunc.nsh"
Name "ChemLab ${VERSION}"
OutFile "${OUTPUT_EXE}"
InstallDir "$LOCALAPPDATA\Programs\ChemLab-${VERSION}"
!define PRODUCT "ChemLab-${VERSION}"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${PRODUCT}"
!define PROGID "ChemLab.Project.${VERSION}"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!define MUI_LICENSEPAGE_CHECKBOX
!insertmacro MUI_PAGE_LICENSE "${__FILEDIR__}\ms-runtime-terms.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Korean"

Function .onInit
    SetRegView 64
    SetShellVarContext current
    IfSilent 0 runtime_terms_accepted
    ${GetParameters} $R0
    ${GetOptions} $R0 "/ACCEPT-MICROSOFT-RUNTIME=" $R1
    ${If} $R1 != "1"
        SetErrorLevel 2
        Abort
    ${EndIf}
    runtime_terms_accepted:
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "64비트 Windows가 필요합니다." /SD IDOK
        Abort
    ${EndIf}
    ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    ${If} $0 != ""
        MessageBox MB_ICONSTOP "이미 설치한 같은 버전을 먼저 제거하세요. 저장한 프로젝트는 유지됩니다." /SD IDOK
        Abort
    ${EndIf}
    ReadRegDWORD $1 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Installed"
    ReadRegDWORD $2 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Major"
    ReadRegDWORD $3 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Minor"
    ReadRegDWORD $4 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Bld"
    ${VersionCompare} "$2.$3.$4" "${VC_MIN}" $5
    ${If} $1 != 1
    ${OrIf} $5 == 2
        MessageBox MB_ICONSTOP "Microsoft Visual C++ v14 x64 재배포 패키지를 설치한 뒤 다시 시작하세요. 공식 다운로드: https://aka.ms/vc14/vc_redist.x64.exe" /SD IDOK
        Abort
    ${EndIf}
FunctionEnd

Section "ChemLab 프로그램 및 시작 메뉴" Main
    SectionIn RO
    ; Use an empty destination so setup never overwrites an unrelated file.
    FindFirst $0 $1 "$INSTDIR\*"
    ${While} $1 != ""
        ${If} $1 != "."
        ${AndIf} $1 != ".."
            FindClose $0
            MessageBox MB_ICONSTOP "비어 있는 설치 폴더를 선택하세요." /SD IDOK
            Abort
        ${EndIf}
        FindNext $0 $1
    ${EndWhile}
    FindClose $0
    SetOutPath "$INSTDIR"
    File /r "${PAYLOAD}\*.*"
    SetOutPath "$INSTDIR\licenses"
    File /oname=NSIS-COPYING.txt "${NSISDIR}\COPYING"
    File /oname=MICROSOFT-RUNTIME-TERMS.txt "${__FILEDIR__}\ms-runtime-terms.txt"
    SetOutPath "$INSTDIR"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateShortcut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\ChemLab.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "ChemLab ${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\ChemLab.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section /o "바탕 화면 바로 가기" DesktopShortcut
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "DesktopShortcut" 1
    CreateShortcut "$DESKTOP\${PRODUCT}.lnk" "$INSTDIR\ChemLab.exe"
SectionEnd

Section /o ".chemlab 파일의 연결 프로그램에 추가" Association
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "FileAssociation" 1
    WriteRegStr HKCU "Software\Classes\${PROGID}" "" "ChemLab 프로젝트"
    WriteRegStr HKCU "Software\Classes\${PROGID}\shell\open\command" "" '"$INSTDIR\ChemLab.exe" "%1"'
    WriteRegStr HKCU "Software\Classes\.chemlab\OpenWithProgids" "${PROGID}" ""
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext current
    ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    ${If} $0 != "$INSTDIR"
        MessageBox MB_ICONSTOP "설치 위치 기록을 확인할 수 없습니다." /SD IDOK
        Abort
    ${EndIf}
    !include "${REMOVE_MANIFEST}"
    Delete "$SMPROGRAMS\${PRODUCT}.lnk"
    ReadRegDWORD $1 HKCU "${UNINSTALL_KEY}" "DesktopShortcut"
    ${If} $1 == 1
        Delete "$DESKTOP\${PRODUCT}.lnk"
    ${EndIf}
    Delete "$INSTDIR\licenses\NSIS-COPYING.txt"
    Delete "$INSTDIR\licenses\MICROSOFT-RUNTIME-TERMS.txt"
    RMDir "$INSTDIR\licenses"
    ReadRegDWORD $1 HKCU "${UNINSTALL_KEY}" "FileAssociation"
    ${If} $1 == 1
        DeleteRegKey HKCU "Software\Classes\${PROGID}"
        DeleteRegValue HKCU "Software\Classes\.chemlab\OpenWithProgids" "${PROGID}"
        DeleteRegKey /ifempty HKCU "Software\Classes\.chemlab\OpenWithProgids"
        DeleteRegKey /ifempty HKCU "Software\Classes\.chemlab"
    ${EndIf}
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
