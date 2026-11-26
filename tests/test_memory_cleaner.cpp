#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "memory_cleaner.hpp"

namespace {

using namespace quickmem;

// 轻量断言辅助，避免额外引入重型测试框架依赖
int g_failedAssertions = 0;

#define EXPECT_TRUE(cond)                                                              \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "[FAIL] %s:%d: EXPECT_TRUE(%s)\n", __FILE__, __LINE__, #cond); \
            ++g_failedAssertions;                                                      \
        }                                                                              \
    } while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(actual, expected)                                                    \
    do {                                                                               \
        if (!((actual) == (expected))) {                                               \
            std::fprintf(stderr, "[FAIL] %s:%d: EXPECT_EQ(%s, %s)\n", __FILE__, __LINE__, #actual, #expected); \
            ++g_failedAssertions;                                                      \
        }                                                                              \
    } while (0)

// 操作系统出口替身：拦截底层系统调用并记录精确调用序列、入参与模拟返回值
class FakeSystemMemoryBackend final : public ISystemMemoryBackend {
public:
    bool lockAlreadyHeld = false;
    bool lockCurrentlyHeld = false;
    int acquireLockCalls = 0;
    int releaseLockCalls = 0;

    std::vector<MemorySnapshot> snapshotSequence;
    std::size_t snapshotIndex = 0;

    std::vector<std::uint64_t> tickSequence{1000, 1042};
    std::size_t tickIndex = 0;

    PrivilegeState privilegesToReturn{};

    bool kernelEmptyWsResult = true;
    std::int32_t kernelEmptyWsStatus = 0;

    bool kernelFileCacheResult = true;
    std::uint32_t kernelFileCacheError = 0;

    bool kernelCombineResult = true;
    std::uint64_t kernelPagesCombined = 0;
    std::int32_t kernelCombineStatus = 0;

    bool kernelModifiedResult = true;
    std::int32_t kernelModifiedStatus = 0;

    bool kernelStandbyResult = true;
    std::int32_t kernelStandbyStatus = 0;

    bool kernelRegistryResult = true;
    std::int32_t kernelRegistryStatus = 0;

    bool enumerateResult = true;
    std::vector<std::uint32_t> enumeratedPids;
    std::uint32_t selfPid = 999;
    std::set<std::uint32_t> accessDeniedPids;
    std::vector<std::uint32_t> trimmedPids;

    bool trimSelfResult = true;
    bool soundResult = true;
    std::vector<SoundCue> playedSounds;
    std::vector<std::string> callLog;

    bool TryAcquireSingleInstanceLock() override {
        ++acquireLockCalls;
        callLog.push_back("AcquireLock");
        if (lockAlreadyHeld) {
            return false;
        }
        lockCurrentlyHeld = true;
        return true;
    }

    void ReleaseSingleInstanceLock() override {
        ++releaseLockCalls;
        callLog.push_back("ReleaseLock");
        lockCurrentlyHeld = false;
    }

    bool QueryMemorySnapshot(MemorySnapshot& outSnapshot) override {
        callLog.push_back("QuerySnapshot");
        if (snapshotIndex >= snapshotSequence.size()) {
            outSnapshot = MemorySnapshot{};
            return false;
        }
        outSnapshot = snapshotSequence[snapshotIndex++];
        return outSnapshot.valid;
    }

    std::uint64_t QueryTickCountMs() override {
        if (tickIndex >= tickSequence.size()) {
            return tickSequence.empty() ? 0 : tickSequence.back();
        }
        return tickSequence[tickIndex++];
    }

    PrivilegeState EnableMemoryPrivileges() override {
        callLog.push_back("EnablePrivileges");
        return privilegesToReturn;
    }

    bool KernelEmptyWorkingSets(std::int32_t& outStatus) override {
        callLog.push_back("KernelEmptyWorkingSets");
        outStatus = kernelEmptyWsStatus;
        return kernelEmptyWsResult;
    }

    bool KernelFlushSystemFileCache(std::uint32_t& outError) override {
        callLog.push_back("KernelFlushSystemFileCache");
        outError = kernelFileCacheError;
        return kernelFileCacheResult;
    }

    bool KernelCombinePhysicalMemory(
        std::uint64_t& outPagesCombined,
        std::int32_t& outStatus) override {
        callLog.push_back("KernelCombinePhysicalMemory");
        outPagesCombined = kernelPagesCombined;
        outStatus = kernelCombineStatus;
        return kernelCombineResult;
    }

    bool KernelFlushModifiedList(std::int32_t& outStatus) override {
        callLog.push_back("KernelFlushModifiedList");
        outStatus = kernelModifiedStatus;
        return kernelModifiedResult;
    }

    bool KernelPurgeStandbyList(std::int32_t& outStatus) override {
        callLog.push_back("KernelPurgeStandbyList");
        outStatus = kernelStandbyStatus;
        return kernelStandbyResult;
    }

    bool KernelFlushRegistryCache(std::int32_t& outStatus) override {
        callLog.push_back("KernelFlushRegistryCache");
        outStatus = kernelRegistryStatus;
        return kernelRegistryResult;
    }

    bool EnumerateProcesses(ProcessIdCallback callback, void* context) override {
        callLog.push_back("EnumerateProcesses");
        if (!enumerateResult) {
            return false;
        }
        for (std::uint32_t pid : enumeratedPids) {
            callback(pid, context);
        }
        return true;
    }

    std::uint32_t GetCurrentProcessIdValue() override {
        return selfPid;
    }

    bool TrimProcessWorkingSet(std::uint32_t pid) override {
        if (accessDeniedPids.count(pid) > 0) {
            return false;
        }
        trimmedPids.push_back(pid);
        return true;
    }

    bool TrimCurrentProcessWorkingSet() override {
        callLog.push_back("TrimSelf");
        return trimSelfResult;
    }

    bool PlayCompletionSound(SoundCue cue) override {
        callLog.push_back("PlaySound");
        playedSounds.push_back(cue);
        return soundResult;
    }
};

constexpr std::uint64_t kMiB = 1024ULL * 1024ULL;

void TestUserModeStandardCleanup() {
    FakeSystemMemoryBackend backend;
    backend.snapshotSequence = {
        MemorySnapshot{true, 16384 * kMiB, 3000 * kMiB, 82},
        MemorySnapshot{true, 16384 * kMiB, 4250 * kMiB, 74},
    };
    backend.enumeratedPids = {0, 4, 100, 200, 999, 300, 400};
    backend.accessDeniedPids = {200, 400};
    backend.tickSequence = {5000, 5035};

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    const CleanResult result = cleaner.Run(options);

    EXPECT_FALSE(result.alreadyRunning);
    EXPECT_EQ(result.mode, CleanMode::kUserMode);
    EXPECT_EQ(result.reclaimedBytes, 1250 * kMiB);
    EXPECT_EQ(result.elapsedMs, 35ULL);
    EXPECT_TRUE(result.userStats.enumerationExecuted);
    EXPECT_TRUE(result.userStats.enumerationSucceeded);
    EXPECT_EQ(result.userStats.skippedSystemOrSelfCount, 3U);
    EXPECT_EQ(result.userStats.trimmedCount, 2U);
    EXPECT_EQ(result.userStats.accessDeniedCount, 2U);
    EXPECT_TRUE(result.userStats.selfTrimmed);
    EXPECT_EQ(backend.trimmedPids.size(), 2U);
    EXPECT_EQ(backend.trimmedPids[0], 100U);
    EXPECT_EQ(backend.trimmedPids[1], 300U);

    // 非提权模式下禁止触发任何内核系统信息写入调用
    EXPECT_FALSE(result.kernelStats.workingSetsCleared);
    EXPECT_FALSE(result.kernelStats.fileCacheFlushed);
    EXPECT_FALSE(result.kernelStats.standbyListPurged);

    EXPECT_TRUE(result.soundPlayed);
    EXPECT_EQ(backend.playedSounds.size(), 1U);
    EXPECT_EQ(backend.playedSounds[0], SoundCue::kStandardComplete);
    EXPECT_FALSE(backend.lockCurrentlyHeld);
    EXPECT_EQ(backend.acquireLockCalls, 1);
    EXPECT_EQ(backend.releaseLockCalls, 1);
}

void TestKernelDeepModeStrictOrder() {
    FakeSystemMemoryBackend backend;
    backend.privilegesToReturn = PrivilegeState{true, true, true, true};
    backend.kernelPagesCombined = 12345;
    backend.snapshotSequence = {
        MemorySnapshot{true, 16384 * kMiB, 2500 * kMiB, 85},
        MemorySnapshot{true, 16384 * kMiB, 8100 * kMiB, 51},
    };
    backend.tickSequence = {100, 220};

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    const CleanResult result = cleaner.Run(options);

    EXPECT_EQ(result.mode, CleanMode::kKernelDeepMode);
    EXPECT_EQ(result.reclaimedBytes, 5600 * kMiB);
    EXPECT_EQ(result.elapsedMs, 120ULL);
    EXPECT_TRUE(result.kernelStats.workingSetsCleared);
    EXPECT_TRUE(result.kernelStats.fileCacheFlushed);
    EXPECT_TRUE(result.kernelStats.pagesCombined);
    EXPECT_EQ(result.kernelStats.pagesCombinedCount, 12345ULL);
    EXPECT_TRUE(result.kernelStats.modifiedListFlushed);
    EXPECT_TRUE(result.kernelStats.standbyListPurged);
    EXPECT_TRUE(result.kernelStats.registryCacheFlushed);

    // 内核已全量清空所有进程工作集，不应再重复做用户态遍历
    EXPECT_FALSE(result.userStats.enumerationExecuted);
    EXPECT_TRUE(result.userStats.selfTrimmed);

    EXPECT_EQ(backend.playedSounds.size(), 1U);
    EXPECT_EQ(backend.playedSounds[0], SoundCue::kDeepComplete);

    const std::vector<std::string> expectedOrder = {
        "AcquireLock",
        "QuerySnapshot",
        "EnablePrivileges",
        "KernelEmptyWorkingSets",
        "KernelFlushSystemFileCache",
        "KernelCombinePhysicalMemory",
        "KernelFlushModifiedList",
        "KernelPurgeStandbyList",
        "KernelFlushRegistryCache",
        "TrimSelf",
        "QuerySnapshot",
        "PlaySound",
        "ReleaseLock",
    };
    EXPECT_EQ(backend.callLog.size(), expectedOrder.size());
    for (std::size_t i = 0; i < expectedOrder.size() && i < backend.callLog.size(); ++i) {
        EXPECT_EQ(backend.callLog[i], expectedOrder[i]);
    }
}

void TestKernelPartialFailureFallbackToUserEnum() {
    FakeSystemMemoryBackend backend;
    backend.privilegesToReturn = PrivilegeState{true, true, true, true};
    backend.kernelEmptyWsResult = false;
    backend.kernelEmptyWsStatus = static_cast<std::int32_t>(0xC0000061L);
    backend.kernelFileCacheResult = true;
    backend.kernelStandbyResult = true;
    backend.enumeratedPids = {4, 512, 999};
    backend.snapshotSequence = {
        MemorySnapshot{true, 8192 * kMiB, 1024 * kMiB, 88},
        MemorySnapshot{true, 8192 * kMiB, 2048 * kMiB, 75},
    };

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    const CleanResult result = cleaner.Run(options);

    EXPECT_FALSE(result.kernelStats.workingSetsCleared);
    EXPECT_EQ(result.kernelStats.workingSetsStatus, static_cast<std::int32_t>(0xC0000061L));
    EXPECT_TRUE(result.kernelStats.fileCacheFlushed);
    EXPECT_TRUE(result.kernelStats.standbyListPurged);
    EXPECT_EQ(result.mode, CleanMode::kKernelDeepMode);

    // 内核工作集清理失败时必须自动回退至用户态遍历补齐
    EXPECT_TRUE(result.userStats.enumerationExecuted);
    EXPECT_EQ(result.userStats.trimmedCount, 1U);
    EXPECT_EQ(backend.trimmedPids.size(), 1U);
    EXPECT_EQ(backend.trimmedPids[0], 512U);
}

void TestIncreaseQuotaOnlyPartialPrivilege() {
    FakeSystemMemoryBackend backend;
    backend.privilegesToReturn = PrivilegeState{false, false, false, true};
    backend.enumeratedPids = {777};
    backend.snapshotSequence = {
        MemorySnapshot{true, 8192 * kMiB, 2000 * kMiB, 75},
        MemorySnapshot{true, 8192 * kMiB, 2500 * kMiB, 69},
    };

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    const CleanResult result = cleaner.Run(options);

    EXPECT_TRUE(result.kernelStats.fileCacheFlushed);
    EXPECT_FALSE(result.kernelStats.workingSetsCleared);
    EXPECT_FALSE(result.kernelStats.standbyListPurged);
    EXPECT_TRUE(result.userStats.enumerationExecuted);
    EXPECT_EQ(result.userStats.trimmedCount, 1U);
    EXPECT_EQ(result.mode, CleanMode::kKernelDeepMode);
}

void TestSingleInstanceAntiDoubleClick() {
    FakeSystemMemoryBackend backend;
    backend.lockAlreadyHeld = true;

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    const CleanResult result = cleaner.Run(options);

    EXPECT_TRUE(result.alreadyRunning);
    EXPECT_EQ(result.mode, CleanMode::kSkippedAlreadyRunning);
    EXPECT_FALSE(result.soundPlayed);
    EXPECT_EQ(backend.acquireLockCalls, 1);
    EXPECT_EQ(backend.releaseLockCalls, 0);
    EXPECT_EQ(backend.callLog.size(), 1U);
    EXPECT_EQ(backend.callLog[0], std::string("AcquireLock"));
}

void TestMemorySnapshotUnderflowProtection() {
    FakeSystemMemoryBackend backend;
    backend.snapshotSequence = {
        MemorySnapshot{true, 16384 * kMiB, 4096 * kMiB, 75},
        MemorySnapshot{true, 16384 * kMiB, 3900 * kMiB, 76},
    };
    backend.tickSequence = {500, 480};

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    options.enableSound = false;
    const CleanResult result = cleaner.Run(options);

    EXPECT_EQ(result.reclaimedBytes, 0ULL);
    EXPECT_EQ(result.elapsedMs, 0ULL);
    EXPECT_EQ(result.before.availPhysBytes, 4096 * kMiB);
    EXPECT_EQ(result.after.availPhysBytes, 3900 * kMiB);
    EXPECT_EQ(backend.playedSounds.size(), 0U);
}

void TestExtremeDegradationWhenAllOsCallsFail() {
    FakeSystemMemoryBackend backend;
    backend.enumerateResult = false;
    backend.trimSelfResult = false;
    backend.soundResult = false;

    MemoryCleaner cleaner(backend);
    CleanOptions options{};
    const CleanResult result = cleaner.Run(options);

    EXPECT_FALSE(result.alreadyRunning);
    EXPECT_EQ(result.mode, CleanMode::kUserMode);
    EXPECT_FALSE(result.before.valid);
    EXPECT_FALSE(result.after.valid);
    EXPECT_EQ(result.reclaimedBytes, 0ULL);
    EXPECT_TRUE(result.userStats.enumerationExecuted);
    EXPECT_FALSE(result.userStats.enumerationSucceeded);
    EXPECT_FALSE(result.userStats.selfTrimmed);
    EXPECT_FALSE(result.soundPlayed);
    EXPECT_FALSE(backend.lockCurrentlyHeld);
    EXPECT_EQ(backend.releaseLockCalls, 1);
}

void TestCommandLineParsingAndOptionalStages() {
    const CleanOptions defaultOpts = ParseCommandLine(nullptr);
    EXPECT_TRUE(defaultOpts.enableSound);
    EXPECT_FALSE(defaultOpts.printStats);
    EXPECT_TRUE(defaultOpts.flushModifiedList);
    EXPECT_TRUE(defaultOpts.purgeStandbyList);

    const CleanOptions customOpts =
        ParseCommandLine(L"  \"--SILENT\" /Stats --unknown-arg --NO-MODIFIED --no-standby  ");
    EXPECT_FALSE(customOpts.enableSound);
    EXPECT_TRUE(customOpts.printStats);
    EXPECT_FALSE(customOpts.flushModifiedList);
    EXPECT_FALSE(customOpts.purgeStandbyList);

    FakeSystemMemoryBackend backend;
    backend.privilegesToReturn = PrivilegeState{true, true, true, true};
    MemoryCleaner cleaner(backend);
    const CleanResult result = cleaner.Run(customOpts);

    EXPECT_TRUE(result.kernelStats.workingSetsCleared);
    EXPECT_FALSE(result.kernelStats.modifiedListFlushed);
    EXPECT_FALSE(result.kernelStats.standbyListPurged);
    EXPECT_EQ(backend.playedSounds.size(), 0U);
}

void TestStatsReportFormatting() {
    CleanResult skipped{};
    skipped.alreadyRunning = true;
    skipped.mode = CleanMode::kSkippedAlreadyRunning;

    char buffer[512]{};
    const std::size_t skippedLen = FormatStatsReport(skipped, buffer, sizeof(buffer));
    EXPECT_TRUE(skippedLen > 0);
    EXPECT_TRUE(std::strstr(buffer, "SKIPPED") != nullptr);

    CleanResult normal{};
    normal.mode = CleanMode::kUserMode;
    normal.elapsedMs = 28;
    normal.before = MemorySnapshot{true, 16384 * kMiB, 2048 * kMiB, 87};
    normal.after = MemorySnapshot{true, 16384 * kMiB, 3072 * kMiB, 81};
    normal.reclaimedBytes = 1024 * kMiB;
    normal.userStats.trimmedCount = 42;
    normal.userStats.selfTrimmed = true;

    const std::size_t normalLen = FormatStatsReport(normal, buffer, sizeof(buffer));
    EXPECT_TRUE(normalLen > 0);
    EXPECT_TRUE(std::strstr(buffer, "USER_FAST") != nullptr);
    EXPECT_TRUE(std::strstr(buffer, "+1024.0 MiB") != nullptr);
    EXPECT_TRUE(std::strstr(buffer, "42 trimmed") != nullptr);

    // 极小缓冲区与空指针边界安全保护
    char tiny[8]{};
    const std::size_t tinyLen = FormatStatsReport(normal, tiny, sizeof(tiny));
    EXPECT_EQ(tinyLen, 7U);
    EXPECT_EQ(tiny[7], '\0');
    EXPECT_EQ(FormatStatsReport(normal, nullptr, 16), 0U);
    EXPECT_EQ(FormatStatsReport(normal, tiny, 0), 0U);
}

}  // namespace

int main() {
    TestUserModeStandardCleanup();
    TestKernelDeepModeStrictOrder();
    TestKernelPartialFailureFallbackToUserEnum();
    TestIncreaseQuotaOnlyPartialPrivilege();
    TestSingleInstanceAntiDoubleClick();
    TestMemorySnapshotUnderflowProtection();
    TestExtremeDegradationWhenAllOsCallsFail();
    TestCommandLineParsingAndOptionalStages();
    TestStatsReportFormatting();

    if (g_failedAssertions > 0) {
        std::fprintf(stderr, "Unit tests FAILED with %d assertion error(s).\n", g_failedAssertions);
        return 1;
    }

    std::printf("All 9 QuickMemClean unit test suites PASSED.\n");
    return 0;
}
