; QuickMemClean Windows 10/11 单文件安装与卸载打包脚本（NSIS 3.x Unicode）

Unicode True
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

; 基本应用信息定义
!define APP_NAME "QuickMemClean"
!define APP_DISPLAY_NAME "QuickMemClean 轻量内存清理工具"
!define APP_VERSION "1.0.0"
!define APP_VERSION_FULL "1.0.0.0"
!define APP_PUBLISHER "QuickMemClean"
!define APP_EXE "QuickMemClean.exe"
!define UNINSTALL_EXE "Uninstall.exe"

!define REG_APP_KEY "Software\QuickMemClean"
!define REG_UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\QuickMemClean"

Name "${APP_DISPLAY_NAME} ${APP_VERSION}"
OutFile "..\dist\QuickMemClean-Setup-${APP_VERSION}.exe"

; 默认每用户安装至 %LOCALAPPDATA%\Programs\QuickMemClean，安装与卸载均无需弹出 UAC
InstallDir "$LOCALAPPDATA\Programs\${APP_NAME}"
InstallDirRegKey HKCU "${REG_APP_KEY}" "InstallDir"
RequestExecutionLevel user
ShowInstDetails show
ShowUnInstDetails show

; 安装程序文件版本属性（右键 -> 属性 -> 详细信息）
VIProductVersion "${APP_VERSION_FULL}"
VIAddVersionKey /LANG=2052 "ProductName" "${APP_DISPLAY_NAME}"
VIAddVersionKey /LANG=2052 "FileDescription" "${APP_DISPLAY_NAME} 安装程序"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=2052 "FileVersion" "${APP_VERSION_FULL}"
VIAddVersionKey /LANG=2052 "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "LegalCopyright" "Local Open Utility"

; Modern UI 2 界面与自定义图标配置
!define MUI_ICON "..\src\app.ico"
!define MUI_UNICON "..\src\app.ico"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC

!define MUI_WELCOMEPAGE_TITLE "欢迎安装 ${APP_DISPLAY_NAME}"
!define MUI_WELCOMEPAGE_TEXT "本向导将在您的计算机上安装 ${APP_NAME} ${APP_VERSION}（Windows 10 / 11 64 位超轻量一键内存清理工具）。$\r$\n$\r$\n· 双击即自动清理内存，无界面弹窗、无后台常驻$\r$\n· 支持随时通过系统「应用」列表或卸载程序彻底移除$\r$\n$\r$\n点击「下一步」继续。"

; 安装完成页：提供「立即运行一次清理」与「用记事本查看 README」两个可选项
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "立即运行一次内存清理"
!define MUI_FINISHPAGE_RUN_NOTCHECKED
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "查看使用说明 (README.md)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION OpenReadmeInNotepad
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED

; 安装向导页面顺序
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

; 卸载向导页面顺序
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

; 简体中文语言包
!insertmacro MUI_LANGUAGE "SimpChinese"

; 使用系统自带记事本打开 README.md，避免未关联 Markdown 编辑器的电脑弹出「选择打开方式」
Function OpenReadmeInNotepad
    Exec 'notepad.exe "$INSTDIR\README.md"'
FunctionEnd

Section "核心程序与使用说明（必选）" SecCore
    SectionIn RO

    SetOutPath "$INSTDIR"
    File "..\dist\${APP_EXE}"
    File "..\README.md"

    ; 生成独立卸载程序
    WriteUninstaller "$INSTDIR\${UNINSTALL_EXE}"

    ; 创建开始菜单快捷方式目录
    CreateDirectory "$SMPROGRAMS\${APP_NAME}"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0 SW_SHOWNORMAL "" "双击一键快速清理内存"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\使用说明 (README).lnk" "notepad.exe" '"$INSTDIR\README.md"'
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\卸载 ${APP_NAME}.lnk" "$INSTDIR\${UNINSTALL_EXE}" "" "$INSTDIR\${UNINSTALL_EXE}" 0

    ; 记录安装目录以便后续覆盖升级复用
    WriteRegStr HKCU "${REG_APP_KEY}" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "${REG_APP_KEY}" "Version" "${APP_VERSION}"

    ; 计算实际安装体积（KB）并注册到 Windows「设置 -> 应用 / 控制面板卸载程序」
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    IntFmt $0 "0x%08X" $0

    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "DisplayName" "${APP_DISPLAY_NAME}"
    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "Publisher" "${APP_PUBLISHER}"
    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE},0"
    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\${UNINSTALL_EXE}"'
    WriteRegStr HKCU "${REG_UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\${UNINSTALL_EXE}" /S'
    WriteRegDWORD HKCU "${REG_UNINSTALL_KEY}" "EstimatedSize" "$0"
    WriteRegDWORD HKCU "${REG_UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${REG_UNINSTALL_KEY}" "NoRepair" 1

    ; 刷新系统图标缓存
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section "创建桌面快捷方式" SecDesktop
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0 SW_SHOWNORMAL "" "双击一键快速清理内存"
    WriteRegDWORD HKCU "${REG_APP_KEY}" "DesktopShortcut" 1
SectionEnd

Section "Uninstall"
    ; 精确移除已安装的程序文件，避免使用 RMDir /r 误伤用户自定义父目录中的其他文件
    Delete "$INSTDIR\${APP_EXE}"
    Delete "$INSTDIR\README.md"
    Delete "$INSTDIR\${UNINSTALL_EXE}"
    RMDir "$INSTDIR"

    ; 移除开始菜单快捷方式与目录
    Delete "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk"
    Delete "$SMPROGRAMS\${APP_NAME}\使用说明 (README).lnk"
    Delete "$SMPROGRAMS\${APP_NAME}\卸载 ${APP_NAME}.lnk"
    RMDir "$SMPROGRAMS\${APP_NAME}"

    ; 仅当安装时创建过桌面快捷方式时移除桌面 .lnk（绝不触碰用户手动保留的其他文件）
    ReadRegDWORD $0 HKCU "${REG_APP_KEY}" "DesktopShortcut"
    ${If} $0 == 1
        Delete "$DESKTOP\${APP_NAME}.lnk"
    ${EndIf}

    ; 清理注册表卸载登记与安装记录
    DeleteRegKey HKCU "${REG_UNINSTALL_KEY}"
    DeleteRegKey HKCU "${REG_APP_KEY}"

    ; 刷新系统图标缓存
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd
