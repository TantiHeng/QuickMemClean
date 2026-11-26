#pragma once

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

#include "cleaner_types.hpp"

namespace quickmem {

// Windows 原生后端实现：仅依赖 kernel32 / advapi32 与已映射的 ntdll，避免加载 UI 子系统 DLL
class Win32MemoryBackend final : public ISystemMemoryBackend {
public:
    Win32MemoryBackend() noexcept;
    ~Win32MemoryBackend() override;

    Win32MemoryBackend(const Win32MemoryBackend&) = delete;
    Win32MemoryBackend& operator=(const Win32MemoryBackend&) = delete;

    bool TryAcquireSingleInstanceLock() override;
    void ReleaseSingleInstanceLock() override;
    bool QueryMemorySnapshot(MemorySnapshot& outSnapshot) override;
    std::uint64_t QueryTickCountMs() override;
    PrivilegeState EnableMemoryPrivileges() override;

    bool KernelEmptyWorkingSets(std::int32_t& outStatus) override;
    bool KernelFlushSystemFileCache(std::uint32_t& outError) override;
    bool KernelCombinePhysicalMemory(
        std::uint64_t& outPagesCombined,
        std::int32_t& outStatus) override;
    bool KernelFlushModifiedList(std::int32_t& outStatus) override;
    bool KernelPurgeStandbyList(std::int32_t& outStatus) override;
    bool KernelFlushRegistryCache(std::int32_t& outStatus) override;

    bool EnumerateProcesses(ProcessIdCallback callback, void* context) override;
    std::uint32_t GetCurrentProcessIdValue() override;
    bool TrimProcessWorkingSet(std::uint32_t pid) override;
    bool TrimCurrentProcessWorkingSet() override;
    bool PlayCompletionSound(SoundCue cue) override;

private:
    using NtSetSystemInformationFn = LONG(NTAPI*)(ULONG, PVOID, ULONG);

    bool InvokeMemoryListCommand(ULONG command, std::int32_t& outStatus) noexcept;

    HANDLE singleInstanceMutex_;
    NtSetSystemInformationFn ntSetSystemInformation_;
};

}  // namespace quickmem
