#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include "memory_cleaner.hpp"
#include "win32_backend.hpp"

namespace {

// 仅在命令行显式传入 --stats 时输出统计文本，兼容父控制台直接显示与管道/文件重定向
void WriteStatsToParentOutput(const char* text, std::size_t length) noexcept {
    if (text == nullptr || length == 0) {
        return;
    }

    HANDLE output = ::GetStdHandle(STD_OUTPUT_HANDLE);
    bool attachedConsole = false;
    if (output == nullptr || output == INVALID_HANDLE_VALUE ||
        ::GetFileType(output) == FILE_TYPE_UNKNOWN) {
        if (::AttachConsole(ATTACH_PARENT_PROCESS)) {
            attachedConsole = true;
            output = ::GetStdHandle(STD_OUTPUT_HANDLE);
        }
    }

    if (output != nullptr && output != INVALID_HANDLE_VALUE &&
        ::GetFileType(output) != FILE_TYPE_UNKNOWN) {
        DWORD consoleMode = 0;
        if (::GetFileType(output) == FILE_TYPE_CHAR && ::GetConsoleMode(output, &consoleMode)) {
            wchar_t wideBuf[1024]{};
            const int wideLen = ::MultiByteToWideChar(
                CP_UTF8,
                0,
                text,
                static_cast<int>(length),
                wideBuf,
                static_cast<int>(sizeof(wideBuf) / sizeof(wideBuf[0])));
            if (wideLen > 0) {
                DWORD writtenChars = 0;
                ::WriteConsoleW(output, wideBuf, static_cast<DWORD>(wideLen), &writtenChars, nullptr);
            }
        } else {
            DWORD writtenBytes = 0;
            ::WriteFile(output, text, static_cast<DWORD>(length), &writtenBytes, nullptr);
        }
    }

    if (attachedConsole) {
        ::FreeConsole();
    }
}

}  // namespace

// Windows 无控制台子系统入口：双击运行时零黑窗闪烁，自动执行清理后毫秒级退出
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    const quickmem::CleanOptions options = quickmem::ParseCommandLine(lpCmdLine);

    quickmem::Win32MemoryBackend backend;
    quickmem::MemoryCleaner cleaner(backend);
    const quickmem::CleanResult result = cleaner.Run(options);

    if (options.printStats) {
        char report[1024]{};
        const std::size_t reportLen = quickmem::FormatStatsReport(result, report, sizeof(report));
        WriteStatsToParentOutput(report, reportLen);
    }

    return 0;
}
