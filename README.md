# QuickMemClean

[中文说明](#中文说明) | [English](#english)

> **Ultra-lightweight Windows 10 / 11 (x64) C++17 one-click memory cleaner** — zero UI, zero console flash, zero background resident service, zero external runtime dependencies.
>
> **专为低配 Windows 10 / 11（64 位）打造的超轻量 C++17 一键内存清理工具** — 无界面、无黑窗闪烁、无常驻后台进程、零第三方运行时依赖，双击即清、毫秒级退出。

---

## 中文说明

### 核心特性

- **极低冷/热启动开销**：采用 `WINDOWS_GUI` 无控制台子系统，禁用 C++ 异常与 RTTI，核心清理路径零动态堆分配；不加载 `USER32`、`GDI32`、`SHELL32` 等重型界面库，仅依赖系统常驻的 `KERNEL32`、`ADVAPI32` 与 Windows 内置 UCRT。
- **自适应双模式清理**：
  - **直接双击（默认免 UAC 弹窗）**：自动遍历裁剪当前用户会话内所有可访问进程（浏览器、IDE、聊天与办公软件等）的工作集，完成后发出 **1 声极短提示音（50 ms）** 并立即退出。
  - **右键 → 以管理员身份运行（内核深度清理）**：自动启用 `SeProfileSingleProcessPrivilege`、`SeIncreaseQuotaPrivilege` 与 `SeDebugPrivilege`，依次执行全系统工作集清空、系统文件缓存刷空、物理内存页去重合并、修改页刷盘、备用列表（Standby List）清空与注册表缓存清理，完成后发出 **2 声上升短提示音（100 ms）** 以示区分。
- **防连点重入保护**：通过会话级命名互斥体 `Local\QuickMemClean_SingleInstance_v1` 拦截短时间内的重复双击，已有实例运行中时新实例毫秒级静默退出。
- **完全离线、隐私安全**：不联网、不写开机自启、不常驻系统托盘、不收集任何数据。

### 系统要求

- **操作系统**：Windows 10 / Windows 11（64 位 / x64）
- **运行依赖**：无（无需 .NET 或 VC++ 运行库，开箱即用）

### 下载与安装（Releases `v1.0.0`）

前往本仓库 **Releases** 页面按需下载：

- **安装版（推荐）**：`QuickMemClean-v1.0.0-win10-x64-setup.exe`
  - 简体中文图形安装向导，默认安装至 `%LOCALAPPDATA%\Programs\QuickMemClean`（免 UAC，可自定义安装目录）。
  - 安装后包含主程序 `QuickMemClean.exe`、独立卸载程序 `Uninstall.exe` 与本 `README.md`，支持创建桌面/开始菜单快捷方式，并自动注册至 Windows「设置 → 应用」卸载列表。
- **绿色便携版（Win10 / Win11 解压即用）**：`QuickMemClean-v1.0.0-win10-x64-portable.zip`
  - 无需安装，解压后直接双击 `QuickMemClean.exe` 即可自动清理内存，包内附带 `README.md` 与 `LICENSE`。
- **完整源码**：可直接克隆本仓库，或下载 Release 自动生成的 `Source code (zip / tar.gz)`；可使用 `SHA256SUMS.txt` 核验二进制完整性。

### 日常使用与命令行参数

- **日常快速释放**：直接双击 `QuickMemClean` 图标，听到 **1 声短提示音** 即完成。
- **深度内核清理**：右键图标 → **以管理员身份运行**，听到 **2 声上升短提示音** 即完成。
- **可选命令行参数**（不影响正常双击，适合终端测试或自动化脚本，不区分大小写）：

| 参数 | 作用 |
| :--- | :--- |
| `--stats` | 在当前终端输出前后可用内存、释放量（MiB）、内存负载与耗时统计 |
| `--silent` | 关闭清理完成后的短提示音 |
| `--no-modified` | 管理员深度模式下跳过「修改页列表刷盘」（机械硬盘环境下可降低磁盘写入） |
| `--no-standby` | 管理员深度模式下跳过「备用列表清空」 |

```powershell
& "$env:LOCALAPPDATA\Programs\QuickMemClean\QuickMemClean.exe" --stats --silent
```

### 卸载方式

支持任意一种标准方式彻底卸载（自动清除程序文件、快捷方式与注册表项，零残留）：

1. 打开 Windows **设置 → 应用 → 已安装的应用**（或控制面板「程序和功能」），找到 **QuickMemClean 轻量内存清理工具** 点击「卸载」；
2. 打开开始菜单 **QuickMemClean** 文件夹，点击「**卸载 QuickMemClean**」；
3. 运行安装目录下的 `Uninstall.exe`（支持命令行静默卸载：`Uninstall.exe /S`）。

---

## English

### Overview

**QuickMemClean** is a single-purpose, ultra-lightweight native C++17 memory cleaner built for low-spec **Windows 10 / Windows 11 (x64)** machines. Double-click to reclaim memory immediately and exit — no GUI window, no flashing console, no background service, and no third-party runtime dependencies.

### Key Features

- **Minimal Cold & Warm Startup Overhead**: Built with the `WINDOWS_GUI` subsystem (no console flash), compiled without C++ exceptions or RTTI, zero dynamic heap allocation on the core cleaning path, and zero static imports of heavy UI DLLs (`USER32`, `GDI32`, `SHELL32`). Depends exclusively on preloaded core OS libraries (`KERNEL32`, `ADVAPI32`, and Windows built-in UCRT).
- **Adaptive Two-Tier Memory Cleaning**:
  - **Normal Double-Click (Zero UAC Prompt)**: Enumerates and trims working sets of all accessible processes in the current user session (browsers, IDEs, Electron apps, chat/office suites, etc.), then emits **1 short crisp beep (50 ms)** via `kernel32!Beep` and exits.
  - **Run as Administrator (Deep Kernel Cleanup)**: Automatically enables `SeProfileSingleProcessPrivilege`, `SeIncreaseQuotaPrivilege`, and `SeDebugPrivilege`, then executes 6 kernel stages in order: Empty All Working Sets → Flush System File Cache → Combine Identical Physical Pages → Flush Modified Page List → Purge Standby List → Flush Registry Cache, followed by **2 ascending short beeps (100 ms)**.
- **Anti-Double-Click Reentrancy Guard**: Uses a session-scoped named mutex (`Local\QuickMemClean_SingleInstance_v1`) so accidental rapid double-clicks exit silently within milliseconds when an instance is already running.
- **Offline & Self-Contained**: No network access, no startup entries, no system tray resident process, and zero telemetry.

### System Requirements

- **OS**: Windows 10 / Windows 11 (64-bit / x64)
- **Runtime Dependencies**: None (no .NET or VC++ Redistributable required)

### Downloads & Installation (Releases `v1.0.0`)

Download from the GitHub **Releases** page:

- **Installer (Recommended)**: `QuickMemClean-v1.0.0-win10-x64-setup.exe`
  - Per-user installer defaulting to `%LOCALAPPDATA%\Programs\QuickMemClean` (no UAC required; custom directory supported).
  - Installs `QuickMemClean.exe`, standalone `Uninstall.exe`, `README.md`, optional Desktop & Start Menu shortcuts, and registers cleanly under Windows **Settings → Apps → Installed apps**.
- **Portable Archive (Windows 10 / 11 Extract-and-Run)**: `QuickMemClean-v1.0.0-win10-x64-portable.zip`
  - No installation needed — extract anywhere and double-click `QuickMemClean.exe`. Includes `README.md` and `LICENSE`.
- **Source Code**: Clone this repository or download the auto-generated `Source code (zip / tar.gz)` archive on the Release page. Verify binary integrity against `SHA256SUMS.txt`.

### Usage & Optional CLI Flags

- **Standard Cleanup**: Double-click `QuickMemClean` (**1 short beep** on completion).
- **Deep Kernel Cleanup**: Right-click → **Run as administrator** (**2 ascending short beeps** on completion).
- **Optional CLI Flags** (case-insensitive, useful for diagnostics or scheduled tasks):

| Flag | Description |
| :--- | :--- |
| `--stats` | Prints pre/post available RAM, reclaimed MiB, memory load, and elapsed ms to the parent console |
| `--silent` | Disables the completion sound cue |
| `--no-modified` | Skips flushing the Modified Page List in elevated mode (reduces HDD disk writes) |
| `--no-standby` | Skips purging the Standby List in elevated mode |

```powershell
& "$env:LOCALAPPDATA\Programs\QuickMemClean\QuickMemClean.exe" --stats --silent
```

### Uninstall

Remove cleanly with zero leftover files, shortcuts, or registry keys via any of the following:

1. Windows **Settings → Apps → Installed apps** (or Control Panel → Programs and Features) → **QuickMemClean** → Uninstall;
2. Start Menu → **QuickMemClean** → **卸载 QuickMemClean**;
3. Run `Uninstall.exe` in the installation folder (supports silent uninstall via `Uninstall.exe /S`).

---

## Project Layout & Build / 项目结构与自行编译

```text
quick-mem-clean/
├── src/                    # C++17 core orchestration, Win32/NTDLL backend, manifest, icon & RC
│   ├── cleaner_types.hpp   # Data contracts & OS backend interface
│   ├── memory_cleaner.*    # Platform-neutral cleaning pipeline, CLI parser & report formatter
│   ├── win32_backend.*     # Win32 / NTDLL implementation & named mutex guard
│   ├── main.cpp            # WINDOWS_GUI entry point
│   ├── app.manifest        # asInvoker manifest & Win10/11 compatibility GUIDs
│   ├── app.ico             # Multi-resolution transparent icon (16px–256px)
│   └── app.rc              # Windows resource script
├── tests/                  # Isolated unit test suite (9 boundary & degradation test suites)
│   └── test_memory_cleaner.cpp
├── installer/              # NSIS 3.x installer & uninstaller script
│   └── QuickMemClean.nsi
├── build.ps1               # Build & test script (supports zig c++ or MinGW-w64 g++)
├── LICENSE                 # MIT License
└── README.md               # Bilingual documentation (CN / EN)
```

### Build & Test from Source

Requires either `zig` (`zig c++`) or `MinGW-w64` (`g++` + `windres`):

```powershell
# Build & run all 9 unit test suites with MinGW-w64
.\build.ps1 -RunTests

# Or build & run tests with portable zig
.\build.ps1 -ZigExe "path\to\zig.exe" -RunTests
```

### Build Installer Package

Requires NSIS 3.x (`makensis.exe`):

```powershell
makensis.exe .\installer\QuickMemClean.nsi
```

---

## License

Released under the [MIT License](./LICENSE).
