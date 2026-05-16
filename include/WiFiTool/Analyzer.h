#pragma once

#include "WiFiTool/Models.h"

#include <vector>

namespace wifi {

// 负责把扫描结果转换成候选 80 MHz 信道的评分。
// 这个类不依赖 Windows/Linux 平台 API，便于单元测试和后续接入 GUI。
class Analyzer {
public:
    // 对一次扫描结果做完整分析，并返回按分数排序的候选列表和最终推荐。
    AnalysisResult analyze(const ScanResult& scan, const ScoringWeights& weights = {}) const;

private:
    // 按国家/地区构造候选 80 MHz 信道块，并应用保守的法规过滤。
    std::vector<ChannelBlock> buildCandidateBlocks(const std::string& countryCode) const;
    // 将 RSSI 转成可解释的扣分。强信号 AP 的影响明显高于弱信号 AP。
    static double networkPenaltyDbm(int signalDbm);
    // 计算某个网络与候选 80 MHz 块的频谱重叠比例。
    static double overlapRatio80MHz(const ChannelBlock& block, const Network& network);
    // 是否存在任何频谱重叠。
    static bool overlaps80MHz(const ChannelBlock& block, const Network& network);
    // 将异常/未知带宽归一化到评分支持的 20/40/80/160 MHz 档位。
    static int normalizedWidth(int widthMHz);
};

} // namespace wifi
