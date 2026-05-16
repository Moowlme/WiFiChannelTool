#pragma once

#include <string>
#include <vector>

namespace wifi {

struct ScoringWeights {
    double interference = 1.0;
    double density = 1.0;
    double strongSignal = 1.0;
    double dfs = 1.0;
    double regulatory = 1.0;
    double stability = 1.0;
};

// Wi-Fi 所在频段。分析器目前只对 5 GHz 做 80 MHz 推荐，
// 但扫描结果会同时展示 2.4 GHz / 5 GHz / 6 GHz，便于人工判断环境。
enum class Band {
    Unknown,
    GHz2_4,
    GHz5,
    GHz6
};

// 扫描到的一个 BSSID。
// 注意：同一个 SSID 可能对应多个 BSSID，例如 Mesh、多 AP、双频同名或访客网络；
// 因此评分时以 BSSID 为单位，而不是以 SSID 名称去重。
struct Network {
    // 网络名称；隐藏网络可能为空，输出时显示为 <hidden>。
    std::string ssid;
    // AP 的 MAC 地址，是区分同名网络的关键字段。
    std::string bssid;
    // 主信道。Windows WLAN API 通过中心频率换算得到，Linux nmcli 直接提供。
    int channel = 0;
    // 频率，单位 MHz。频率比信道更适合做频段判断。
    int frequencyMHz = 0;
    // RSSI，单位 dBm。数值越接近 0 信号越强，例如 -40 dBm 强于 -80 dBm。
    int signalDbm = -100;
    // 估计/解析得到的信道宽度，单位 MHz。Windows 优先从 HT/VHT Operation IE 解析。
    int widthMHz = 20;
    // 安全类型，例如 WPA2-Personal。该字段只用于报告，不参与当前评分。
    std::string security;
};

// 一次扫描的完整结果。
struct ScanResult {
    // regulatory domain / 国家码。Windows 通常拿不到，建议用 --country 手动覆盖。
    std::string countryCode;
    // 当前连接信息用于输出和“当前信道”稳定性提示；当前 AP 仍会作为频谱占用参与评分。
    std::string currentSsid;
    std::string currentBssid;
    int currentChannel = 0;
    // 用户期望分析的带宽。当前分析器按 80 MHz 设计。
    int requestedBandwidthMHz = 80;
    // 扫描到的所有 BSSID。
    std::vector<Network> networks;
    // 采集过程中遇到的限制或降级说明。
    std::vector<std::string> warnings;
};

// 一个候选 80 MHz 信道块。
// primaryChannel 是用户通常在路由器后台配置的主信道；
// centerChannel 是 80 MHz 频谱块的中心信道，重叠分析主要依赖它。
struct ChannelBlock {
    int primaryChannel = 0;
    int centerChannel = 0;
    int centerFrequencyMHz = 0;
    int widthMHz = 80;
    // DFS 信道可能更干净，但存在雷达检测、CAC 等待和兼容性风险。
    bool dfs = false;
    // 预留字段：部分国家/地区会区分室内外使用规则。
    bool indoorOnly = false;
    // 按当前保守法规规则是否允许推荐。
    bool allowed = true;
    std::string note;
};

// 某个候选信道块的评分明细。
struct ChannelScore {
    ChannelBlock block;
    // 最终推荐分，限制在 0 到 100。越高越适合作为新 AP/新设备的信道。
    double score = 0.0;
    // 由 RSSI、带宽和频谱重叠比例共同产生的扣分。
    double interferencePenalty = 0.0;
    // 重叠 BSSID 数量导致的密度扣分。
    double densityPenalty = 0.0;
    // 很近的强信号 AP 额外扣分，避免“一个强 AP”被平均掉。
    double strongSignalPenalty = 0.0;
    // DFS 风险扣分。
    double dfsPenalty = 0.0;
    // 国别码未知或法规限制带来的扣分。
    double regulatoryPenalty = 0.0;
    // 非 DFS、当前信道等稳定性加分；实现上只抵消负载扣分，不抵消法规/DFS 风险。
    double stabilityBonus = 0.0;
    // 重叠网络里最强的 RSSI，便于解释推荐原因。
    double strongestOverlapDbm = -100.0;
    int overlappingNetworks = 0;
    // 面向用户的解释文本。
    std::vector<std::string> reasons;
};

// 分析结果：所有候选排序 + 第一名推荐 + 透传/新增 warning。
struct AnalysisResult {
    std::vector<ChannelScore> scores;
    ChannelScore recommendation;
    std::vector<std::string> warnings;
};

// 基础换算工具函数。统一放在模型层，避免平台扫描器和分析器各写一套。
Band bandFromFrequency(int frequencyMHz);
int channelToFrequencyMHz(int channel);
int frequencyToChannel(int frequencyMHz);
std::string bandName(Band band);

} // namespace wifi
