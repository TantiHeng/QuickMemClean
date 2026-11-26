#pragma once

#include <cstddef>
#include <cstdint>

namespace quickmem {

// 内存清理实际执行模式
enum class CleanMode : std::uint8_t {
    // 已有同类实例正在清理，本次触发直接静默跳过
    kSkippedAlreadyRunning = 0,
    // 标准用户权限模式：裁剪当前用户可访问进程与自身工作集
    kUserMode = 1,
    // 管理员内核深度模式：执行内核级内存列表与系统缓存清理
    kKernelDeepMode = 2,
};

// 清理完成后的提示音类型
enum class SoundCue : std::uint8_t {
    // 不播放提示音
    kNone = 0,
    // 标准用户模式清理完成提示音
    kStandardComplete = 1,
    // 管理员深度模式清理完成提示音
    kDeepComplete = 2,
};

// 单次清理运行配置项
struct CleanOptions {
    // 清理结束后是否发出极短系统提示音
    bool enableSound = true;
    // 是否在命令行模式下输出前后内存统计信息
    bool printStats = false;
    // 内核深度清理时是否刷新修改页列表
    bool flushModifiedList = true;
    // 内核深度清理时是否清空备用列表
    bool purgeStandbyList = true;
};

// 物理内存状态快照
struct MemorySnapshot {
    bool valid = false;
    std::uint64_t totalPhysBytes = 0;
    std::uint64_t availPhysBytes = 0;
    std::uint32_t memoryLoadPercent = 0;
};

// 进程令牌权限与特权开启状态
struct PrivilegeState {
    bool isElevated = false;
    bool debugPrivilege = false;
    bool profileSingleProcess = false;
    bool increaseQuota = false;
};

// 内核级内存清理各子阶段执行结果
struct KernelCleanStats {
    bool workingSetsCleared = false;
    std::int32_t workingSetsStatus = 0;

    bool fileCacheFlushed = false;
    std::uint32_t fileCacheError = 0;

    bool pagesCombined = false;
    std::uint64_t pagesCombinedCount = 0;
    std::int32_t combineStatus = 0;

    bool modifiedListFlushed = false;
    std::int32_t modifiedListStatus = 0;

    bool standbyListPurged = false;
    std::int32_t standbyListStatus = 0;

    bool registryCacheFlushed = false;
    std::int32_t registryCacheStatus = 0;
};

// 用户态进程工作集遍历裁剪统计
struct UserTrimStats {
    bool enumerationExecuted = false;
    bool enumerationSucceeded = false;
    std::uint32_t trimmedCount = 0;
    std::uint32_t accessDeniedCount = 0;
    std::uint32_t skippedSystemOrSelfCount = 0;
    bool selfTrimmed = false;
};

// 一次完整清理流程的汇总结果
struct CleanResult {
    bool alreadyRunning = false;
    CleanMode mode = CleanMode::kUserMode;
    PrivilegeState privileges{};
    MemorySnapshot before{};
    MemorySnapshot after{};
    std::uint64_t reclaimedBytes = 0;
    KernelCleanStats kernelStats{};
    UserTrimStats userStats{};
    std::uint64_t elapsedMs = 0;
    bool soundPlayed = false;
};

// 进程枚举回调函数签名，避免在无堆分配路径中构造临时容器
using ProcessIdCallback = void (*)(std::uint32_t pid, void* context);

// 操作系统内存清理底层出口接口，隔离核心编排逻辑与 Win32/NTDLL 系统调用
class ISystemMemoryBackend {
public:
    virtual ~ISystemMemoryBackend() = default;

    // 尝试获取单实例防重入锁；若已有实例运行返回 false
    virtual bool TryAcquireSingleInstanceLock() = 0;

    // 释放当前实例持有的单实例防重入锁
    virtual void ReleaseSingleInstanceLock() = 0;

    // 读取当前系统物理内存快照
    virtual bool QueryMemorySnapshot(MemorySnapshot& outSnapshot) = 0;

    // 获取单调递增毫秒计时，用于统计本次清理耗时
    virtual std::uint64_t QueryTickCountMs() = 0;

    // 探测当前令牌提权状态并尽力开启内存清理相关特权
    virtual PrivilegeState EnableMemoryPrivileges() = 0;

    // 内核调用：清空全系统进程工作集
    virtual bool KernelEmptyWorkingSets(std::int32_t& outStatus) = 0;

    // 内核调用：清空系统文件缓存工作集
    virtual bool KernelFlushSystemFileCache(std::uint32_t& outError) = 0;

    // 内核调用：合并相同物理内存页，降低多进程重复占用
    virtual bool KernelCombinePhysicalMemory(
        std::uint64_t& outPagesCombined,
        std::int32_t& outStatus) = 0;

    // 内核调用：将修改页列表刷盘以便后续回收
    virtual bool KernelFlushModifiedList(std::int32_t& outStatus) = 0;

    // 内核调用：清空系统备用内存列表
    virtual bool KernelPurgeStandbyList(std::int32_t& outStatus) = 0;

    // 内核调用：清理注册表配置单元缓存
    virtual bool KernelFlushRegistryCache(std::int32_t& outStatus) = 0;

    // 枚举当前系统活跃进程 PID，逐个交给 callback 处理
    virtual bool EnumerateProcesses(ProcessIdCallback callback, void* context) = 0;

    // 获取当前工具自身的进程 PID
    virtual std::uint32_t GetCurrentProcessIdValue() = 0;

    // 裁剪指定 PID 进程的工作集
    virtual bool TrimProcessWorkingSet(std::uint32_t pid) = 0;

    // 裁剪当前工具自身进程的工作集
    virtual bool TrimCurrentProcessWorkingSet() = 0;

    // 播放清理完成的极短系统提示音
    virtual bool PlayCompletionSound(SoundCue cue) = 0;
};

}  // namespace quickmem
