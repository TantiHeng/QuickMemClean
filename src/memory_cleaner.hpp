#pragma once

#include <cstddef>

#include "cleaner_types.hpp"

namespace quickmem {

// 解析宽字符命令行参数（不含程序名部分），支持 --silent / --stats / --no-modified / --no-standby
CleanOptions ParseCommandLine(const wchar_t* commandLine);

// 内存清理核心编排器：负责防连点保护、权限自适应分层清理、异常降级与耗时/释放量统计
class MemoryCleaner {
public:
    explicit MemoryCleaner(ISystemMemoryBackend& backend) noexcept;

    // 执行单次清理流程并返回结构化统计结果
    CleanResult Run(const CleanOptions& options);

private:
    ISystemMemoryBackend& backend_;
};

// 将清理结果格式化为简洁的 UTF-8 统计报告，写入调用方提供的固定缓冲区
std::size_t FormatStatsReport(const CleanResult& result, char* buffer, std::size_t bufferSize);

}  // namespace quickmem
