#pragma once

#include "WiFiTool/Models.h"

#include <vector>

namespace wifi {

// 纯算法层：把 ScanResult 转换为 5 GHz / 80 MHz 候选信道评分。
// 该类不访问系统 WLAN API，也不连接路由器，适合被 CLI、GUI、服务端或单元测试复用。
class Analyzer {
public:
    // 对一次扫描结果做完整分析。
    //
    // scan:
    //   调用方提供的扫描结果。2.4 GHz 网络会保留在展示数据中，但不会参与 5 GHz 评分。
    // weights:
    //   评分权重，默认全为 1.0。传入负数、NaN 等异常值时实现会回退到 1.0。
    //
    // 返回:
    //   scores 按分数降序排列；recommendation 为 scores.front()；warnings 透传扫描警告。
    AnalysisResult analyze(const ScanResult& scan, const ScoringWeights& weights = {}) const;

private:
    std::vector<ChannelBlock> buildCandidateBlocks(const std::string& countryCode) const;
    static double networkPenaltyDbm(int signalDbm);
    static double overlapRatio80MHz(const ChannelBlock& block, const Network& network);
    static bool overlaps80MHz(const ChannelBlock& block, const Network& network);
    static int normalizedWidth(int widthMHz);
};

} // namespace wifi
