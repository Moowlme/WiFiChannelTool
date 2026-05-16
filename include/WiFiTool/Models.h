#pragma once

#include <string>
#include <vector>

namespace wifi {

// Wi-Fi 频段枚举。当前推荐算法只针对 5 GHz / 80 MHz，
// 但扫描结果会保留 2.4 GHz、5 GHz 和 6 GHz，方便 UI 展示和人工判断。
enum class Band {
    Unknown,
    GHz2_4,
    GHz5,
    GHz6
};

// 扫描到的一个 BSSID。不要按 SSID 去重，因为同名网络可能来自多个 AP、
// Mesh 节点、访客网络或双频同名配置；评分时应按 BSSID 分别计算占用。
struct Network {
    // 网络名称。隐藏网络可能为空，UI/CLI 可以显示为“<隐藏>”。
    std::string ssid;
    // AP 的 MAC 地址，是区分同名网络的关键字段。
    std::string bssid;
    // 主信道。Windows 侧由中心频率换算得到，Linux 侧通常由 nmcli 直接提供。
    int channel = 0;
    // 频率，单位 MHz。频率比信道号更适合做频段识别。
    int frequencyMHz = 0;
    // RSSI，单位 dBm。数值越接近 0 信号越强，例如 -40 dBm 强于 -80 dBm。
    int signalDbm = -100;
    // 估算/解析得到的信道宽度，单位 MHz。Windows 优先解析 HT/VHT 信息元素。
    int widthMHz = 20;
    // 安全类型，仅用于展示，不参与当前评分。
    std::string security;
};

// 一次扫描的完整结果。调用方可以来自真实平台扫描、样例数据或 JSON 输入。
struct ScanResult {
    // regulatory domain / 国别码。为空、00 或 UNKNOWN 时，应用层默认按 CN 处理。
    std::string countryCode;
    // 当前连接信息。用于展示、稳定性加分和路由器上下文。
    std::string currentSsid;
    std::string currentBssid;
    int currentChannel = 0;
    // 用户期望分析的带宽。当前 Analyzer 按 80 MHz 设计，其他值会被归一化提示。
    int requestedBandwidthMHz = 80;
    // 扫描到的所有 BSSID。
    std::vector<Network> networks;
    // 采集、解析或降级过程中产生的非致命提示。
    std::vector<std::string> warnings;
};

// 评分权重。默认 1.0 表示使用基准算法；调高会放大对应因素，调低会减弱对应因素。
struct ScoringWeights {
    double interference = 1.0;
    double density = 1.0;
    double strongSignal = 1.0;
    double dfs = 1.0;
    double regulatory = 1.0;
    double stability = 1.0;
};

// 一个候选 80 MHz 信道块。
struct ChannelBlock {
    // 路由器后台通常配置的主信道。
    int primaryChannel = 0;
    // 80 MHz 频谱块的中心信道，重叠分析主要依赖它。
    int centerChannel = 0;
    int centerFrequencyMHz = 0;
    int widthMHz = 80;
    // DFS 信道可能更干净，但存在雷达检测、CAC 等待和客户端兼容性风险。
    bool dfs = false;
    // 预留字段，后续可用于区分室内/室外规则。
    bool indoorOnly = false;
    // 按当前保守法规规则是否允许推荐。
    bool allowed = true;
    // 面向用户展示的补充说明，例如 UNII 分段或 restricted。
    std::string note;
};

// 某个候选信道块的评分明细。
struct ChannelScore {
    ChannelBlock block;
    // 最终推荐分，范围 0-100，越高越适合作为目标 80 MHz 信道。
    double score = 0.0;
    // RSSI、带宽和频谱重叠共同产生的扣分。
    double interferencePenalty = 0.0;
    // 重叠 BSSID 数量产生的密度扣分。
    double densityPenalty = 0.0;
    // 近距离强信号 AP 的额外扣分。
    double strongSignalPenalty = 0.0;
    // DFS 风险扣分。
    double dfsPenalty = 0.0;
    // 国别码未知或法规限制产生的扣分。
    double regulatoryPenalty = 0.0;
    // 非 DFS、当前信道等稳定性偏好加分。实现上只抵消无线负载，不抵消风险。
    double stabilityBonus = 0.0;
    // 重叠网络中最强 RSSI，用于解释推荐原因。
    double strongestOverlapDbm = -100.0;
    int overlappingNetworks = 0;
    // 面向用户或 UI 的解释文本。
    std::vector<std::string> reasons;
};

// 分析结果：所有候选排序、第一名推荐和透传/新增 warning。
struct AnalysisResult {
    std::vector<ChannelScore> scores;
    ChannelScore recommendation;
    std::vector<std::string> warnings;
};

// 基础换算工具函数。平台扫描器和分析器共用，避免重复实现。
Band bandFromFrequency(int frequencyMHz);
int channelToFrequencyMHz(int channel);
int frequencyToChannel(int frequencyMHz);
std::string bandName(Band band);

} // namespace wifi
