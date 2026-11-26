#include "memory_cleaner.hpp"

#include <cstdio>

namespace quickmem {

namespace {

// 忽略 ASCII 大小写比较宽字符令牌与目标开关名
bool EqualsAsciiIgnoreCase(const wchar_t* start, std::size_t length, const char* expected) {
    for (std::size_t i = 0; i < length; ++i) {
        if (expected[i] == '\0') {
            return false;
        }
        wchar_t ch = start[i];
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
        if (ch != static_cast<wchar_t>(expected[i])) {
            return false;
        }
    }
    return expected[length] == '\0';
}

// 进程枚举回调上下文，用于在零堆分配路径中累计裁剪结果
struct ProcessTrimContext {
    ISystemMemoryBackend* backend;
    std::uint32_t selfPid;
    UserTrimStats* stats;
};

// 单实例锁的 RAII 守卫，确保任何异常或早退路径都能及时释放互斥锁
class SingleInstanceGuard {
public:
    explicit SingleInstanceGuard(ISystemMemoryBackend& backend) noexcept
        : backend_(backend), locked_(backend.TryAcquireSingleInstanceLock()) {}

    ~SingleInstanceGuard() {
        if (locked_) {
            backend_.ReleaseSingleInstanceLock();
        }
    }

    SingleInstanceGuard(const SingleInstanceGuard&) = delete;
    SingleInstanceGuard& operator=(const SingleInstanceGuard&) = delete;

    bool IsLocked() const noexcept { return locked_; }

private:
    ISystemMemoryBackend& backend_;
    bool locked_;
};

// 逐进程执行工作集裁剪：跳过系统保留伪 PID(0/4) 与自身，拒绝访问时静默记数继续
void OnProcessEnumerated(std::uint32_t pid, void* rawContext) {
    auto* ctx = static_cast<ProcessTrimContext*>(rawContext);
    if (pid == 0 || pid == 4 || pid == ctx->selfPid) {
        ++ctx->stats->skippedSystemOrSelfCount;
        return;
    }

    if (ctx->backend->TrimProcessWorkingSet(pid)) {
        ++ctx->stats->trimmedCount;
    } else {
        ++ctx->stats->accessDeniedCount;
    }
}

// 将字节数转换为保留两位小数的 MiB 数值，避免额外依赖浮点格式化库异常
double BytesToMiB(std::uint64_t bytes) noexcept {
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

const char* ModeToLabel(CleanMode mode) noexcept {
    switch (mode) {
        case CleanMode::kSkippedAlreadyRunning:
            return "SKIPPED (already running)";
        case CleanMode::kKernelDeepMode:
            return "KERNEL_DEEP (elevated)";
        case CleanMode::kUserMode:
        default:
            return "USER_FAST (no-UAC)";
    }
}

}  // namespace

CleanOptions ParseCommandLine(const wchar_t* commandLine) {
    CleanOptions options{};
    if (commandLine == nullptr) {
        return options;
    }

    const wchar_t* p = commandLine;
    while (*p != L'\0') {
        while (*p == L' ' || *p == L'\t' || *p == L'\r' || *p == L'\n') {
            ++p;
        }
        if (*p == L'\0') {
            break;
        }

        // 支持带引号或普通空格分隔参数，遇到未知参数时安全忽略
        const wchar_t* tokenStart = p;
        if (*p == L'"') {
            ++p;
            tokenStart = p;
            while (*p != L'\0' && *p != L'"') {
                ++p;
            }
            const std::size_t tokenLen = static_cast<std::size_t>(p - tokenStart);
            if (*p == L'"') {
                ++p;
            }
            if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--silent") ||
                EqualsAsciiIgnoreCase(tokenStart, tokenLen, "/silent")) {
                options.enableSound = false;
            } else if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--stats") ||
                       EqualsAsciiIgnoreCase(tokenStart, tokenLen, "/stats")) {
                options.printStats = true;
            } else if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--no-modified")) {
                options.flushModifiedList = false;
            } else if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--no-standby")) {
                options.purgeStandbyList = false;
            }
            continue;
        }

        while (*p != L'\0' && *p != L' ' && *p != L'\t' && *p != L'\r' && *p != L'\n') {
            ++p;
        }
        const std::size_t tokenLen = static_cast<std::size_t>(p - tokenStart);
        if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--silent") ||
            EqualsAsciiIgnoreCase(tokenStart, tokenLen, "/silent")) {
            options.enableSound = false;
        } else if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--stats") ||
                   EqualsAsciiIgnoreCase(tokenStart, tokenLen, "/stats")) {
            options.printStats = true;
        } else if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--no-modified")) {
            options.flushModifiedList = false;
        } else if (EqualsAsciiIgnoreCase(tokenStart, tokenLen, "--no-standby")) {
            options.purgeStandbyList = false;
        }
    }

    return options;
}

MemoryCleaner::MemoryCleaner(ISystemMemoryBackend& backend) noexcept : backend_(backend) {}

CleanResult MemoryCleaner::Run(const CleanOptions& options) {
    CleanResult result{};

    // 防双击抖动与并发重入：已有清理实例运行时立即退出，不重复触发系统开销与提示音
    SingleInstanceGuard lockGuard(backend_);
    if (!lockGuard.IsLocked()) {
        result.alreadyRunning = true;
        result.mode = CleanMode::kSkippedAlreadyRunning;
        return result;
    }

    const std::uint64_t startMs = backend_.QueryTickCountMs();
    backend_.QueryMemorySnapshot(result.before);
    result.privileges = backend_.EnableMemoryPrivileges();

    bool anyKernelStageSucceeded = false;

    // 阶段 1：若具备内核特权，按「工作集 -> 文件缓存 -> 物理页合并 -> 修改页 -> 备用列表 -> 注册表缓存」顺序深度清理
    if (result.privileges.profileSingleProcess) {
        result.kernelStats.workingSetsCleared =
            backend_.KernelEmptyWorkingSets(result.kernelStats.workingSetsStatus);
        if (result.kernelStats.workingSetsCleared) {
            anyKernelStageSucceeded = true;
        }
    }

    if (result.privileges.increaseQuota) {
        result.kernelStats.fileCacheFlushed =
            backend_.KernelFlushSystemFileCache(result.kernelStats.fileCacheError);
        if (result.kernelStats.fileCacheFlushed) {
            anyKernelStageSucceeded = true;
        }
    }

    if (result.privileges.profileSingleProcess) {
        result.kernelStats.pagesCombined = backend_.KernelCombinePhysicalMemory(
            result.kernelStats.pagesCombinedCount,
            result.kernelStats.combineStatus);
        if (result.kernelStats.pagesCombined) {
            anyKernelStageSucceeded = true;
        }

        if (options.flushModifiedList) {
            result.kernelStats.modifiedListFlushed =
                backend_.KernelFlushModifiedList(result.kernelStats.modifiedListStatus);
            if (result.kernelStats.modifiedListFlushed) {
                anyKernelStageSucceeded = true;
            }
        }

        if (options.purgeStandbyList) {
            result.kernelStats.standbyListPurged =
                backend_.KernelPurgeStandbyList(result.kernelStats.standbyListStatus);
            if (result.kernelStats.standbyListPurged) {
                anyKernelStageSucceeded = true;
            }
        }

        result.kernelStats.registryCacheFlushed =
            backend_.KernelFlushRegistryCache(result.kernelStats.registryCacheStatus);
        if (result.kernelStats.registryCacheFlushed) {
            anyKernelStageSucceeded = true;
        }
    }

    // 阶段 2：若内核全量工作集清理未执行或失败（普通权限或特权不足），自动降级为用户态逐进程裁剪
    if (!result.kernelStats.workingSetsCleared) {
        result.userStats.enumerationExecuted = true;
        ProcessTrimContext ctx{
            &backend_,
            backend_.GetCurrentProcessIdValue(),
            &result.userStats,
        };
        result.userStats.enumerationSucceeded =
            backend_.EnumerateProcesses(&OnProcessEnumerated, &ctx);
    }

    // 阶段 3：最后回收当前清理进程自身的工作集，保证退出前驻留内存最低
    result.userStats.selfTrimmed = backend_.TrimCurrentProcessWorkingSet();

    backend_.QueryMemorySnapshot(result.after);

    // 防止清理期间因后台进程申请内存导致无符号减法下溢
    if (result.before.valid && result.after.valid &&
        result.after.availPhysBytes > result.before.availPhysBytes) {
        result.reclaimedBytes = result.after.availPhysBytes - result.before.availPhysBytes;
    } else {
        result.reclaimedBytes = 0;
    }

    const std::uint64_t endMs = backend_.QueryTickCountMs();
    result.elapsedMs = (endMs >= startMs) ? (endMs - startMs) : 0;
    result.mode = anyKernelStageSucceeded ? CleanMode::kKernelDeepMode : CleanMode::kUserMode;

    if (options.enableSound) {
        const SoundCue cue = (result.mode == CleanMode::kKernelDeepMode)
                                 ? SoundCue::kDeepComplete
                                 : SoundCue::kStandardComplete;
        result.soundPlayed = backend_.PlayCompletionSound(cue);
    }

    return result;
}

std::size_t FormatStatsReport(const CleanResult& result, char* buffer, std::size_t bufferSize) {
    if (buffer == nullptr || bufferSize == 0) {
        return 0;
    }

    int written = 0;
    if (result.alreadyRunning) {
        written = std::snprintf(
            buffer,
            bufferSize,
            "[QuickMemClean] Mode: %s\n",
            ModeToLabel(result.mode));
    } else {
        written = std::snprintf(
            buffer,
            bufferSize,
            "[QuickMemClean]\n"
            "Mode: %s\n"
            "Elapsed: %llu ms\n"
            "Avail RAM: %.1f MiB -> %.1f MiB (Reclaimed: +%.1f MiB)\n"
            "Memory Load: %u%% -> %u%%\n"
            "User Trim: %u trimmed, %u access-denied, %u skipped, self=%s\n"
            "Kernel Stages: ws=%d fileCache=%d combine=%d(%llu pages) modified=%d standby=%d reg=%d\n",
            ModeToLabel(result.mode),
            static_cast<unsigned long long>(result.elapsedMs),
            BytesToMiB(result.before.availPhysBytes),
            BytesToMiB(result.after.availPhysBytes),
            BytesToMiB(result.reclaimedBytes),
            result.before.memoryLoadPercent,
            result.after.memoryLoadPercent,
            result.userStats.trimmedCount,
            result.userStats.accessDeniedCount,
            result.userStats.skippedSystemOrSelfCount,
            result.userStats.selfTrimmed ? "ok" : "fail",
            result.kernelStats.workingSetsCleared ? 1 : 0,
            result.kernelStats.fileCacheFlushed ? 1 : 0,
            result.kernelStats.pagesCombined ? 1 : 0,
            static_cast<unsigned long long>(result.kernelStats.pagesCombinedCount),
            result.kernelStats.modifiedListFlushed ? 1 : 0,
            result.kernelStats.standbyListPurged ? 1 : 0,
            result.kernelStats.registryCacheFlushed ? 1 : 0);
    }

    if (written <= 0) {
        buffer[0] = '\0';
        return 0;
    }

    const std::size_t len = static_cast<std::size_t>(written);
    return (len < bufferSize) ? len : (bufferSize - 1);
}

}  // namespace quickmem
