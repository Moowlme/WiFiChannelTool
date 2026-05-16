#include "WiFiTool/Analyzer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>

namespace wifi {
namespace {

// 国家/地区规则目前采用“保守可用性过滤”。
// bannedCenters 表示不推荐的 80 MHz 中心信道；完整法规会更复杂，
// 这里优先保证普通家用/小办公环境不要推荐明显不合适的块。
struct CountryRule {
    std::set<int> bannedCenters;
    bool preferNonDfs = true;
};

CountryRule ruleForCountry(std::string country) {
    // 输入可能来自命令行或系统，统一转大写后比较。
    std::transform(country.begin(), country.end(), country.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });

    CountryRule rule;
    if (country == "CN") {
        // 中国常见 WLAN 频段包含 5150-5350 MHz 和 5725-5850 MHz。
        // 5470-5725 MHz 对应的 100/116/132 等 80 MHz 块在这里保守禁用。
        rule.bannedCenters = {106, 122, 138};
    } else if (country == "JP") {
        // 日本高信道规则和设备支持更复杂，先对 UNII-3 80 MHz 块做保守处理。
        rule.bannedCenters = {155};
    } else if (country.empty() || country == "00" || country == "UNKNOWN") {
        // 未知国别码时不强行禁用信道，但排序时会增加风险扣分并偏好非 DFS。
        rule.preferNonDfs = true;
    }
    return rule;
}

std::string formatDbm(double dbm) {
    std::ostringstream out;
    out << static_cast<int>(std::round(dbm)) << " dBm";
    return out.str();
}

std::string normalizeCountry(std::string country) {
    std::transform(country.begin(), country.end(), country.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return country;
}

bool isUnknownCountry(const std::string& country) {
    const std::string normalized = normalizeCountry(country);
    return normalized.empty() || normalized == "00" || normalized == "UNKNOWN";
}

double clampScore(double score) {
    // 输出保持 0-100，便于用户理解，也避免强干扰导致出现夸张负分。
    return std::max(0.0, std::min(100.0, score));
}

double safeWeight(double value) {
    if (!std::isfinite(value) || value < 0.0) {
        return 1.0;
    }
    return value;
}

int inferCenterChannel(int primaryChannel, int widthMHz) {
    // 扫描结果通常只给 primary channel，但宽信道的真实占用要看中心信道。
    // 例如 36/40/44/48 都属于 80 MHz center 42 这一块。
    if (widthMHz >= 80) {
        if (primaryChannel >= 36 && primaryChannel <= 48) return 42;
        if (primaryChannel >= 52 && primaryChannel <= 64) return 58;
        if (primaryChannel >= 100 && primaryChannel <= 112) return 106;
        if (primaryChannel >= 116 && primaryChannel <= 128) return 122;
        if (primaryChannel >= 132 && primaryChannel <= 144) return 138;
        if (primaryChannel >= 149 && primaryChannel <= 161) return 155;
    }
    if (widthMHz >= 40) {
        if (primaryChannel == 36 || primaryChannel == 40) return 38;
        if (primaryChannel == 44 || primaryChannel == 48) return 46;
        if (primaryChannel == 52 || primaryChannel == 56) return 54;
        if (primaryChannel == 60 || primaryChannel == 64) return 62;
        if (primaryChannel == 100 || primaryChannel == 104) return 102;
        if (primaryChannel == 108 || primaryChannel == 112) return 110;
        if (primaryChannel == 116 || primaryChannel == 120) return 118;
        if (primaryChannel == 124 || primaryChannel == 128) return 126;
        if (primaryChannel == 132 || primaryChannel == 136) return 134;
        if (primaryChannel == 140 || primaryChannel == 144) return 142;
        if (primaryChannel == 149 || primaryChannel == 153) return 151;
        if (primaryChannel == 157 || primaryChannel == 161) return 159;
    }
    return primaryChannel;
}

} // namespace

Band bandFromFrequency(int frequencyMHz) {
    // 只做主流 Wi-Fi 频段识别。异常频率返回 Unknown，避免误参与 5 GHz 评分。
    if (frequencyMHz >= 2400 && frequencyMHz <= 2500) {
        return Band::GHz2_4;
    }
    if (frequencyMHz >= 4900 && frequencyMHz <= 5900) {
        return Band::GHz5;
    }
    if (frequencyMHz >= 5925 && frequencyMHz <= 7125) {
        return Band::GHz6;
    }
    return Band::Unknown;
}

int channelToFrequencyMHz(int channel) {
    // 2.4 GHz 和 5 GHz 的信道到频率换算公式不同；channel 14 是特殊频点。
    if (channel >= 1 && channel <= 13) {
        return 2407 + channel * 5;
    }
    if (channel == 14) {
        return 2484;
    }
    if (channel >= 32 && channel <= 177) {
        return 5000 + channel * 5;
    }
    return 0;
}

int frequencyToChannel(int frequencyMHz) {
    // WLAN API 提供的是中心频率，分析器内部仍需要信道号用于块映射。
    if (frequencyMHz == 2484) {
        return 14;
    }
    if (frequencyMHz >= 2412 && frequencyMHz <= 2472) {
        return (frequencyMHz - 2407) / 5;
    }
    if (frequencyMHz >= 5160 && frequencyMHz <= 5885) {
        return (frequencyMHz - 5000) / 5;
    }
    return 0;
}

std::string bandName(Band band) {
    switch (band) {
    case Band::GHz2_4: return "2.4 GHz";
    case Band::GHz5: return "5 GHz";
    case Band::GHz6: return "6 GHz";
    default: return "Unknown";
    }
}

AnalysisResult Analyzer::analyze(const ScanResult& scan, const ScoringWeights& weights) const {
    AnalysisResult result;
    result.warnings = scan.warnings;
    const ScoringWeights effectiveWeights{
        safeWeight(weights.interference),
        safeWeight(weights.density),
        safeWeight(weights.strongSignal),
        safeWeight(weights.dfs),
        safeWeight(weights.regulatory),
        safeWeight(weights.stability)
    };
    if (scan.requestedBandwidthMHz != 80) {
        result.warnings.push_back("Analyzer is tuned for 80 MHz; non-80 MHz request was normalized to 80 MHz.");
    }

    auto candidates = buildCandidateBlocks(scan.countryCode);
    if (candidates.empty()) {
        result.warnings.push_back("No 5 GHz 80 MHz candidate blocks were available for the detected regulatory domain.");
        return result;
    }

    for (const auto& block : candidates) {
        ChannelScore score;
        score.block = block;

        if (!block.allowed) {
            // 法规保守规则判定不可用的块直接压到 0 分，避免被推荐。
            score.score = 0.0;
            score.regulatoryPenalty = 100.0;
            score.reasons.push_back("Not allowed by conservative regulatory rule.");
            result.scores.push_back(score);
            continue;
        }

        for (const auto& network : scan.networks) {
            // 目标是 5 GHz / 80 MHz 信道选择，2.4 GHz 不参与候选块干扰评分。
            const int freq = network.frequencyMHz > 0 ? network.frequencyMHz : channelToFrequencyMHz(network.channel);
            if (bandFromFrequency(freq) != Band::GHz5) {
                continue;
            }

            if (overlaps80MHz(block, network)) {
                // 一个 BSSID 是否“算干扰”，取决于它的频谱区间是否和候选块相交。
                // 当前连接的自家 AP 也会计入，因为本工具面向新设备/新 AP 选信道。
                score.overlappingNetworks++;
                score.strongestOverlapDbm = std::max(score.strongestOverlapDbm, static_cast<double>(network.signalDbm));
                const double overlapRatio = overlapRatio80MHz(block, network);
                const double widthWeight = std::sqrt(static_cast<double>(normalizedWidth(network.widthMHz)) / 80.0);
                const double networkPenalty = networkPenaltyDbm(network.signalDbm) * widthWeight * overlapRatio *
                    effectiveWeights.interference;
                score.interferencePenalty += networkPenalty;
                if (network.signalDbm >= -55) {
                    score.strongSignalPenalty += 10.0 * overlapRatio * effectiveWeights.strongSignal;
                } else if (network.signalDbm >= -65) {
                    score.strongSignalPenalty += 4.0 * overlapRatio * effectiveWeights.strongSignal;
                }
            }
        }

        score.densityPenalty = std::min(18.0,
            static_cast<double>(score.overlappingNetworks) * 1.5 +
            std::max(0, score.overlappingNetworks - 3) * 2.0) * effectiveWeights.density;

        if (isUnknownCountry(scan.countryCode)) {
            // Windows 通常拿不到 regulatory domain。未知时仍可分析，但要降低置信度。
            score.regulatoryPenalty = 2.0 * effectiveWeights.regulatory;
            score.reasons.push_back("Regulatory domain is unknown; score confidence is reduced.");
        }

        if (block.dfs) {
            // DFS 并不代表不能用，只是有雷达检测、CAC 等待和客户端兼容性风险。
            score.dfsPenalty = (isUnknownCountry(scan.countryCode) ? 11.0 : 8.0) * effectiveWeights.dfs;
            score.reasons.push_back("DFS channel: usable on many devices, but radar detection can force a move.");
        } else {
            score.stabilityBonus += 4.0 * effectiveWeights.stability;
            score.reasons.push_back("Non-DFS block: generally more stable for client compatibility.");
        }

        if (scan.currentChannel != 0) {
            // 如果候选块包含当前主信道，说明保持现状/微调的切换成本更低。
            // 这个加分只抵消负载扣分，不抵消法规或 DFS 风险。
            Network currentNetwork;
            currentNetwork.channel = scan.currentChannel;
            currentNetwork.widthMHz = 20;
            if (overlaps80MHz(block, currentNetwork)) {
                score.stabilityBonus += 2.0 * effectiveWeights.stability;
                score.reasons.push_back("Contains the current primary channel, so switching cost may be lower.");
            }
        }

        const double loadPenalty = score.interferencePenalty + score.densityPenalty + score.strongSignalPenalty;
        // stabilityBonus 只抵消无线负载，不允许把 unknown country / DFS 风险“抹平”。
        const double loadAfterStability = std::max(0.0, loadPenalty - score.stabilityBonus);
        const double riskPenalty = score.dfsPenalty + score.regulatoryPenalty;
        score.score = clampScore(100.0 - loadAfterStability - riskPenalty);

        if (score.overlappingNetworks == 0) {
            score.reasons.push_back("No detected overlapping 5 GHz networks.");
        } else {
            score.reasons.push_back("Overlaps " + std::to_string(score.overlappingNetworks) +
                " network(s); strongest overlap around " + formatDbm(score.strongestOverlapDbm) + ".");
        }

        std::ostringstream breakdown;
        breakdown << "Score = 100"
                  << " - interference " << std::fixed << std::setprecision(1) << score.interferencePenalty
                  << " - density " << score.densityPenalty
                  << " - strong-signal " << score.strongSignalPenalty
                  << " + stability-offset " << score.stabilityBonus
                  << " - DFS/regulatory " << riskPenalty << ".";
        score.reasons.push_back(breakdown.str());

        std::ostringstream weightSummary;
        weightSummary << "Weights: interference=" << std::fixed << std::setprecision(2) << effectiveWeights.interference
                      << ", density=" << effectiveWeights.density
                      << ", strong-signal=" << effectiveWeights.strongSignal
                      << ", DFS=" << effectiveWeights.dfs
                      << ", regulatory=" << effectiveWeights.regulatory
                      << ", stability=" << effectiveWeights.stability << ".";
        score.reasons.push_back(weightSummary.str());

        result.scores.push_back(score);
    }

    std::sort(result.scores.begin(), result.scores.end(), [](const ChannelScore& a, const ChannelScore& b) {
        // 排序规则：先比分数；分数接近时优先非 DFS；再优先稳定性加分高的块。
        if (std::abs(a.score - b.score) > 0.001) {
            return a.score > b.score;
        }
        if (a.block.dfs != b.block.dfs) {
            return !a.block.dfs;
        }
        if (std::abs(a.stabilityBonus - b.stabilityBonus) > 0.001) {
            return a.stabilityBonus > b.stabilityBonus;
        }
        return a.block.primaryChannel < b.block.primaryChannel;
    });

    if (!result.scores.empty()) {
        result.recommendation = result.scores.front();
    }

    return result;
}

std::vector<ChannelBlock> Analyzer::buildCandidateBlocks(const std::string& countryCode) const {
    const CountryRule rule = ruleForCountry(countryCode);
    // 5 GHz 的 80 MHz 规划可以看成若干个连续的四信道块。
    // primaryChannel 是常见路由器后台展示的入口；centerChannel 才是频谱重叠分析的核心。
    std::vector<ChannelBlock> blocks = {
        {36, 42, channelToFrequencyMHz(42), 80, false, false, true, "UNII-1"},
        {52, 58, channelToFrequencyMHz(58), 80, true, false, true, "UNII-2A DFS"},
        {100, 106, channelToFrequencyMHz(106), 80, true, false, true, "UNII-2C DFS"},
        {116, 122, channelToFrequencyMHz(122), 80, true, false, true, "UNII-2C DFS"},
        {132, 138, channelToFrequencyMHz(138), 80, true, false, true, "UNII-2C DFS"},
        {149, 155, channelToFrequencyMHz(155), 80, false, false, true, "UNII-3"}
    };

    for (auto& block : blocks) {
        if (rule.bannedCenters.count(block.centerChannel) != 0) {
            block.allowed = false;
            block.note += " restricted";
        }
    }
    return blocks;
}

double Analyzer::networkPenaltyDbm(int signalDbm) {
    // 分段 RSSI 扣分让最终分数更容易解释：
    // 一个 -45 dBm 的近距离 AP，应该明显重于多个 -85 dBm 的远距离 AP。
    if (signalDbm >= -50) {
        return 45.0;
    }
    if (signalDbm >= -60) {
        return 30.0 + (signalDbm + 60) * 1.5;
    }
    if (signalDbm >= -70) {
        return 15.0 + (signalDbm + 70) * 1.5;
    }
    if (signalDbm >= -80) {
        return 6.0 + (signalDbm + 80) * 0.9;
    }
    if (signalDbm >= -90) {
        return 2.0 + (signalDbm + 90) * 0.4;
    }
    return 1.0;
}

double Analyzer::overlapRatio80MHz(const ChannelBlock& block, const Network& network) {
    // 返回“候选 80 MHz 块中有多少比例被该网络覆盖”。
    // 比例而不是 bool 可以区分 20/40/80/160 MHz 对候选块的不同影响。
    const int channel = network.channel != 0 ? network.channel : frequencyToChannel(network.frequencyMHz);
    if (channel == 0) {
        return 0.0;
    }

    const int width = normalizedWidth(network.widthMHz);
    const int blockLow = channelToFrequencyMHz(block.centerChannel) - block.widthMHz / 2;
    const int blockHigh = channelToFrequencyMHz(block.centerChannel) + block.widthMHz / 2;
    const int networkCenter = channelToFrequencyMHz(inferCenterChannel(channel, width));
    const int networkLow = networkCenter - width / 2;
    const int networkHigh = networkCenter + width / 2;
    const int overlapLow = std::max(blockLow, networkLow);
    const int overlapHigh = std::min(blockHigh, networkHigh);
    if (overlapLow >= overlapHigh) {
        return 0.0;
    }
    return static_cast<double>(overlapHigh - overlapLow) / static_cast<double>(block.widthMHz);
}

bool Analyzer::overlaps80MHz(const ChannelBlock& block, const Network& network) {
    // 和 overlapRatio80MHz 使用同一套区间模型；这里仅用于快速判断是否相交。
    const int channel = network.channel != 0 ? network.channel : frequencyToChannel(network.frequencyMHz);
    if (channel == 0) {
        return false;
    }

    const int width = normalizedWidth(network.widthMHz);
    const int blockLow = channelToFrequencyMHz(block.centerChannel) - block.widthMHz / 2;
    const int blockHigh = channelToFrequencyMHz(block.centerChannel) + block.widthMHz / 2;
    const int networkCenter = channelToFrequencyMHz(inferCenterChannel(channel, width));
    const int networkLow = networkCenter - width / 2;
    const int networkHigh = networkCenter + width / 2;

    // 将信道占用视为频率区间做相交判断。这样比只比较 primary channel 更准确。
    return blockLow < networkHigh && networkLow < blockHigh;
}

int Analyzer::normalizedWidth(int widthMHz) {
    // 扫描器可能给出异常值或缺省值，评分层统一收敛到标准 Wi-Fi 宽度档位。
    if (widthMHz >= 160) return 160;
    if (widthMHz >= 80) return 80;
    if (widthMHz >= 40) return 40;
    return 20;
}

} // namespace wifi
