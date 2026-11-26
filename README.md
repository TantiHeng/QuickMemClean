# QuickMemClean — 超轻量 Windows 一键内存清理工具

专为低配 Windows 10 / Windows 11（64 位）设备打造的单一功能快速内存清理工具。采用纯 C++17 与原生 Win32 / NTDLL 接口编写，**无界面、无黑窗闪烁、无常驻后台进程、零第三方运行时依赖**，双击即清、毫秒级退出。

---

## 核心特性

- **极低冷/热启动开销**：使用 `WINDOWS_GUI` 无控制台子系统，禁用 C++ 异常与 RTTI，核心清理链路零动态堆分配；不加载 `USER32`、`GDI32`、`SHELL32` 等重型 UI 子系统 DLL，仅依赖系统常驻的 `KERNEL32`、`ADVAPI32` 与 Windows 内置 UCRT。
- **自适应双模式清理**：
  - **直接双击（默认免 UAC 弹窗）**：自动遍历裁剪当前用户会话内所有可访问进程（浏览器、IDE、聊天/办公软件等）的工作集，完成后发出 **1 声极短提示音（50 ms）** 并立即退出。
  - **右键 → 以管理员身份运行（内核深度清理）**：自动启用 `SeProfileSingleProcessPrivilege`、`SeIncreaseQuotaPrivilege` 与 `SeDebugPrivilege`，依次执行全系统工作集清空、系统文件缓存刷空、物理内存页去重合并、修改页刷盘、备用列表（Standby List）清空与注册表缓存清理，完成后发出 **2 声上升短提示音（100 ms）** 以示区分。
- **防连点重入保护**：通过会话级命名互斥体 `Local\QuickMemClean_SingleInstance_v1` 拦截短时间内的误连点，已有实例执行中时新实例立即静默退出，避免重复争抢磁盘与 CPU。
- **安全离线、零后台常驻**：不联网、不写开机自启、不驻留托盘、不收集任何数据。

---

## 系统要求

- **操作系统**：Windows 10 / Windows 11（64 位 / x64）
- **运行依赖**：无（开箱即用，无需安装 .NET 或 VC++ 运行库）

---

## 安装与使用

### 1. 获取方式（Releases `v1.0.0`）
在 GitHub Releases 页面按需下载以下任一版本：
- **安装版（推荐）**：`QuickMemClean-v1.0.0-win10-x64-setup.exe`
  - 双击运行简体中文安装向导，默认安装至当前用户目录 `%LOCALAPPDATA%\Programs\QuickMemClean`（免 UAC，可自定义路径）。
  - 安装后自动包含主程序 `QuickMemClean.exe`、独立卸载程序 `Uninstall.exe`、`README.md`，并可选创建桌面与开始菜单快捷方式及 Windows「设置 → 应用」卸载项。
- **绿色便携版（Win10 / Win11 解压即用）**：`QuickMemClean-v1.0.0-win10-x64-portable.zip`
  - 无需安装，解压后直接双击 `QuickMemClean.exe` 即可清理内存，包内附带 `README.md` 与 `LICENSE`。
- **完整源码**：可直接克隆仓库，或下载 Release 自动生成的 `Source code (zip / tar.gz)`；二进制完整性可通过 `SHA256SUMS.txt` 核对。

### 2. 日常使用
- **快速释放用户应用内存（推荐日常使用）**：直接双击桌面或开始菜单中的 **QuickMemClean** 图标，听到 **1 声短提示音** 即表示清理完成。
- **深度清空系统缓存与备用列表**：右键 **QuickMemClean** 图标 → 选择「**以管理员身份运行**」，确认 UAC 后自动执行内核级 6 阶段深度清理，听到 **2 声上升短提示音** 即表示完成。

### 3. 可选命令行参数（高级用法 / 脚本调用）

正常双击不需要任何参数；如需在终端测试或在计划任务中调用，支持以下开关（不区分大小写）：

| 参数 | 作用 |
| :--- | :--- |
| `--stats` | 清理完成后在当前终端输出前后可用内存、释放量（MiB）、内存负载与耗时统计 |
| `--silent` | 关闭清理完成后的短提示音（适合自动化脚本或静音环境） |
| `--no-modified` | 管理员深度模式下跳过「修改页列表刷盘」（机械硬盘环境下可减少磁盘写入） |
| `--no-standby` | 管理员深度模式下跳过「备用列表清空」 |

示例：

```powershell
& "$env:LOCALAPPDATA\Programs\QuickMemClean\QuickMemClean.exe" --stats --silent
```

---

## 卸载方式

支持以下任意一种标准方式彻底卸载（自动移除程序文件、快捷方式及注册表项，不留残留）：

1. 打开 Windows **设置 → 应用 → 已安装的应用**（或控制面板「程序和功能」），找到 **QuickMemClean 轻量内存清理工具** 点击「卸载」；
2. 打开开始菜单 **QuickMemClean** 文件夹，点击「**卸载 QuickMemClean**」；
3. 直接运行安装目录下的 `Uninstall.exe`（支持命令行静默卸载：`Uninstall.exe /S`）。

---

## 项目目录与自行构建

```text
quick-mem-clean/
├── src/                    # C++17 核心清理逻辑、Win32/NTDLL 后端、清单、图标与资源文件
│   ├── cleaner_types.hpp   # 数据契约与操作系统出口抽象接口
│   ├── memory_cleaner.*    # 平台无关清理编排、参数解析与统计格式化
│   ├── win32_backend.*     # Win32 / NTDLL 底层调用与单实例互斥体实现
│   ├── main.cpp            # WINDOWS_GUI 无黑窗程序入口
│   ├── app.manifest        # asInvoker 清单与 Windows 10/11 兼容性声明
│   ├── app.ico             # 多分辨率透明图标（16px–256px）
│   └── app.rc              # 资源定义文件
├── tests/                  # 与 src/ 物理分离的独立单元测试套件（9 组全分支边界用例）
│   └── test_memory_cleaner.cpp
├── installer/              # NSIS 安装与卸载打包脚本
│   └── QuickMemClean.nsi
├── build.ps1               # C++ 编译与单元测试脚本（支持 zig c++ 或 MinGW g++）
└── README.md               # 本文档
```

### 从源码编译与运行测试
需本机具备 `zig` 或 `MinGW-w64 (g++ + windres)`：

```powershell
# 使用 MinGW-w64 编译并运行 9 组单元测试
.\build.ps1 -RunTests

# 或使用便携 zig 编译并运行测试
.\build.ps1 -ZigExe "path\to\zig.exe" -RunTests
```

### 构建安装包
需具备 NSIS 3.x（`makensis.exe`）：

```powershell
makensis.exe .\installer\QuickMemClean.nsi
```
