#include "win32_backend.hpp"

#include <cstring>
#include <tlhelp32.h>

namespace quickmem {

namespace {

// NTSTATUS 成功判定常量与常用系统信息类别编号
constexpr LONG kStatusNotImplemented = static_cast<LONG>(0xC0000002L);
constexpr ULONG kSystemMemoryListInformation = 80;
constexpr ULONG kSystemCombinePhysicalMemoryInformation = 130;
constexpr ULONG kSystemRegistryReconciliationInformation = 155;

// SYSTEM_MEMORY_LIST_COMMAND 枚举值
constexpr ULONG kMemoryEmptyWorkingSets = 2;
constexpr ULONG kMemoryFlushModifiedList = 3;
constexpr ULONG kMemoryPurgeStandbyList = 4;

// 当前会话级单实例互斥体名称，防止误连点同时并发执行多轮清理
constexpr const wchar_t* kSingleInstanceMutexName = L"Local\\QuickMemClean_SingleInstance_v1";

// 物理内存页去重合并结构体（Windows 10/11 扩展布局）
struct MemoryCombineInformationEx {
    HANDLE handle;
    ULONG_PTR pagesCombined;
    ULONG flags;
};

// 内核句柄轻量 RAII 封装，防止任何分支遗漏 CloseHandle
class ScopedHandle {
public:
    explicit ScopedHandle(HANDLE handle) noexcept : handle_(handle) {}

    ~ScopedHandle() {
        if (IsValid()) {
            ::CloseHandle(handle_);
        }
    }

    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;

    bool IsValid() const noexcept {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }

    HANDLE Get() const noexcept { return handle_; }

private:
    HANDLE handle_;
};

bool IsNtSuccess(LONG status) noexcept {
    return status >= 0;
}

// 开启令牌中的单个指定特权；严格校验 GetLastError() == ERROR_SUCCESS，避免 ERROR_NOT_ALL_ASSIGNED 误判
bool EnableSinglePrivilege(HANDLE token, const wchar_t* privilegeName) noexcept {
    LUID luid{};
    if (!::LookupPrivilegeValueW(nullptr, privilegeName, &luid)) {
        return false;
    }

    TOKEN_PRIVILEGES privileges{};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Luid = luid;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    ::SetLastError(ERROR_SUCCESS);
    if (!::AdjustTokenPrivileges(token, FALSE, &privileges, sizeof(privileges), nullptr, nullptr)) {
        return false;
    }
    return ::GetLastError() == ERROR_SUCCESS;
}

}  // namespace

Win32MemoryBackend::Win32MemoryBackend() noexcept
    : singleInstanceMutex_(nullptr), ntSetSystemInformation_(nullptr) {
    // ntdll.dll 在进程初始化阶段已由加载器映射，GetModuleHandleW 零磁盘 I/O
    HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
    if (ntdll != nullptr) {
        const FARPROC rawProc = ::GetProcAddress(ntdll, "NtSetSystemInformation");
        if (rawProc != nullptr) {
            static_assert(sizeof(ntSetSystemInformation_) == sizeof(rawProc),
                          "Function pointer size mismatch");
            std::memcpy(&ntSetSystemInformation_, &rawProc, sizeof(ntSetSystemInformation_));
        }
    }
}

Win32MemoryBackend::~Win32MemoryBackend() {
    ReleaseSingleInstanceLock();
}

bool Win32MemoryBackend::TryAcquireSingleInstanceLock() {
    if (singleInstanceMutex_ != nullptr) {
        return true;
    }

    HANDLE mutex = ::CreateMutexW(nullptr, FALSE, kSingleInstanceMutexName);
    if (mutex == nullptr) {
        // 极端情况下互斥体创建失败时降级放行，不阻断用户清理诉求
        return true;
    }

    if (::GetLastError() == ERROR_ALREADY_EXISTS) {
        ::CloseHandle(mutex);
        return false;
    }

    singleInstanceMutex_ = mutex;
    return true;
}

void Win32MemoryBackend::ReleaseSingleInstanceLock() {
    if (singleInstanceMutex_ != nullptr) {
        ::CloseHandle(singleInstanceMutex_);
        singleInstanceMutex_ = nullptr;
    }
}

bool Win32MemoryBackend::QueryMemorySnapshot(MemorySnapshot& outSnapshot) {
    outSnapshot = MemorySnapshot{};
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (!::GlobalMemoryStatusEx(&status)) {
        return false;
    }

    outSnapshot.valid = true;
    outSnapshot.totalPhysBytes = static_cast<std::uint64_t>(status.ullTotalPhys);
    outSnapshot.availPhysBytes = static_cast<std::uint64_t>(status.ullAvailPhys);
    outSnapshot.memoryLoadPercent = static_cast<std::uint32_t>(status.dwMemoryLoad);
    return true;
}

std::uint64_t Win32MemoryBackend::QueryTickCountMs() {
    return static_cast<std::uint64_t>(::GetTickCount64());
}

PrivilegeState Win32MemoryBackend::EnableMemoryPrivileges() {
    PrivilegeState state{};
    HANDLE rawToken = nullptr;
    if (!::OpenProcessToken(
            ::GetCurrentProcess(),
            TOKEN_QUERY | TOKEN_ADJUST_PRIVILEGES,
            &rawToken)) {
        return state;
    }
    ScopedHandle token(rawToken);

    TOKEN_ELEVATION elevation{};
    DWORD returnedBytes = 0;
    if (::GetTokenInformation(
            token.Get(),
            TokenElevation,
            &elevation,
            sizeof(elevation),
            &returnedBytes)) {
        state.isElevated = (elevation.TokenIsElevated != 0);
    }

    state.debugPrivilege = EnableSinglePrivilege(token.Get(), SE_DEBUG_NAME);
    state.profileSingleProcess = EnableSinglePrivilege(token.Get(), SE_PROF_SINGLE_PROCESS_NAME);
    state.increaseQuota = EnableSinglePrivilege(token.Get(), SE_INCREASE_QUOTA_NAME);
    return state;
}

bool Win32MemoryBackend::InvokeMemoryListCommand(ULONG command, std::int32_t& outStatus) noexcept {
    if (ntSetSystemInformation_ == nullptr) {
        outStatus = static_cast<std::int32_t>(kStatusNotImplemented);
        return false;
    }

    const LONG status = ntSetSystemInformation_(
        kSystemMemoryListInformation,
        &command,
        static_cast<ULONG>(sizeof(command)));
    outStatus = static_cast<std::int32_t>(status);
    return IsNtSuccess(status);
}

bool Win32MemoryBackend::KernelEmptyWorkingSets(std::int32_t& outStatus) {
    return InvokeMemoryListCommand(kMemoryEmptyWorkingSets, outStatus);
}

bool Win32MemoryBackend::KernelFlushSystemFileCache(std::uint32_t& outError) {
    ::SetLastError(ERROR_SUCCESS);
    // 传入 (SIZE_T)-1 作为最小/最大缓存尺寸指示系统内核立即刷空文件缓存工作集
    const BOOL ok = ::SetSystemFileCacheSize(
        static_cast<SIZE_T>(-1),
        static_cast<SIZE_T>(-1),
        0);
    outError = ok ? 0U : static_cast<std::uint32_t>(::GetLastError());
    return ok != FALSE;
}

bool Win32MemoryBackend::KernelCombinePhysicalMemory(
    std::uint64_t& outPagesCombined,
    std::int32_t& outStatus) {
    outPagesCombined = 0;
    if (ntSetSystemInformation_ == nullptr) {
        outStatus = static_cast<std::int32_t>(kStatusNotImplemented);
        return false;
    }

    MemoryCombineInformationEx info{};
    const LONG status = ntSetSystemInformation_(
        kSystemCombinePhysicalMemoryInformation,
        &info,
        static_cast<ULONG>(sizeof(info)));
    outStatus = static_cast<std::int32_t>(status);
    if (!IsNtSuccess(status)) {
        return false;
    }

    outPagesCombined = static_cast<std::uint64_t>(info.pagesCombined);
    return true;
}

bool Win32MemoryBackend::KernelFlushModifiedList(std::int32_t& outStatus) {
    return InvokeMemoryListCommand(kMemoryFlushModifiedList, outStatus);
}

bool Win32MemoryBackend::KernelPurgeStandbyList(std::int32_t& outStatus) {
    return InvokeMemoryListCommand(kMemoryPurgeStandbyList, outStatus);
}

bool Win32MemoryBackend::KernelFlushRegistryCache(std::int32_t& outStatus) {
    if (ntSetSystemInformation_ == nullptr) {
        outStatus = static_cast<std::int32_t>(kStatusNotImplemented);
        return false;
    }

    const LONG status = ntSetSystemInformation_(
        kSystemRegistryReconciliationInformation,
        nullptr,
        0);
    outStatus = static_cast<std::int32_t>(status);
    return IsNtSuccess(status);
}

bool Win32MemoryBackend::EnumerateProcesses(ProcessIdCallback callback, void* context) {
    if (callback == nullptr) {
        return false;
    }

    ScopedHandle snapshot(::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot.IsValid()) {
        return false;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!::Process32FirstW(snapshot.Get(), &entry)) {
        return false;
    }

    do {
        callback(static_cast<std::uint32_t>(entry.th32ProcessID), context);
    } while (::Process32NextW(snapshot.Get(), &entry));

    return true;
}

std::uint32_t Win32MemoryBackend::GetCurrentProcessIdValue() {
    return static_cast<std::uint32_t>(::GetCurrentProcessId());
}

bool Win32MemoryBackend::TrimProcessWorkingSet(std::uint32_t pid) {
    // 仅请求 PROCESS_SET_QUOTA 最小权限，提高非管理员模式下对普通用户进程的裁剪命中率
    ScopedHandle process(::OpenProcess(PROCESS_SET_QUOTA, FALSE, static_cast<DWORD>(pid)));
    if (!process.IsValid()) {
        return false;
    }

    return ::SetProcessWorkingSetSizeEx(
               process.Get(),
               static_cast<SIZE_T>(-1),
               static_cast<SIZE_T>(-1),
               0) != FALSE;
}

bool Win32MemoryBackend::TrimCurrentProcessWorkingSet() {
    return ::SetProcessWorkingSetSizeEx(
               ::GetCurrentProcess(),
               static_cast<SIZE_T>(-1),
               static_cast<SIZE_T>(-1),
               0) != FALSE;
}

bool Win32MemoryBackend::PlayCompletionSound(SoundCue cue) {
    // 直接使用 kernel32!Beep，避免加载 user32/winmm/gdi32 等重型界面与音频封装库，且同步播放不会因进程秒退被截断
    switch (cue) {
        case SoundCue::kStandardComplete:
            return ::Beep(988, 50) != FALSE;
        case SoundCue::kDeepComplete: {
            const BOOL first = ::Beep(988, 45);
            const BOOL second = ::Beep(1319, 55);
            return (first != FALSE) || (second != FALSE);
        }
        case SoundCue::kNone:
        default:
            return false;
    }
}

}  // namespace quickmem
