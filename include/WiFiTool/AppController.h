#pragma once

#include "WiFiTool/Analyzer.h"
#include "WiFiTool/RouterController.h"
#include "WiFiTool/Scanner.h"

#include <filesystem>
#include <optional>
#include <string>

namespace wifi {

// 本地 config.ini 解析结果。
// 该结构只承载路由器连接、国别码、自动应用开关和评分权重，不保存扫描结果。
struct LocalConfig {
    bool loaded = false;
    std::filesystem::path path;
    std::optional<std::string> routerHost;
    std::optional<std::string> routerUser;
    std::optional<std::string> routerPassword;
    std::optional<std::string> routerHostKey;
    std::optional<std::string> plinkPath;
    std::optional<std::string> countryCode;
    std::optional<bool> autoApply;
    ScoringWeights scoringWeights;
};

// 应用层一次运行请求。CLI 和 Qt UI 都通过它调用核心流程。
struct AppRunOptions {
    // 使用内置样例数据，不访问真实无线网卡。
    bool useSampleScan = false;
    // 从 JSON 文件读取扫描数据；为空时使用平台扫描器。
    std::string inputJsonPath;
    // 显式国别码。优先级高于路由器、扫描器和默认 CN。
    std::string countryOverride;
    // 是否先读取路由器状态。
    bool readRouter = false;
    // 是否把推荐信道写回路由器。为 true 时会隐含读取路由器状态。
    bool applyRouter = false;
    RouterConnectionOptions router;
    ScoringWeights scoringWeights;
};

// 应用层一次运行结果。
struct AppRunResult {
    // 原始扫描结果，应用国别码优先级后保留。
    ScanResult scan;
    // 展示用扫描结果。读取路由器时会隐藏受控路由器自己的 5 GHz BSSID。
    ScanResult displayScan;
    // 评分用扫描结果。读取路由器时会排除受控路由器自己的 5 GHz BSSID，并注入当前信道。
    ScanResult analysisScan;
    AnalysisResult analysis;
    std::optional<RouterStatus> routerBefore;
    std::optional<RouterStatus> routerAfter;
    // true 表示实际修改并重载了路由器 Wi-Fi。
    bool routerChanged = false;
    // 从 displayScan 中隐藏的受控路由器 BSSID 数量。
    std::size_t hiddenManagedBssids = 0;
};

// 从当前目录和可执行文件目录寻找 config.ini。
LocalConfig loadLocalConfig(const char* argv0);

// 把 config.ini 中的路由器字段应用到连接选项。
void applyConfigToRouterOptions(const LocalConfig& config, RouterConnectionOptions& options);

// 用环境变量覆盖路由器连接选项，便于 CI 或临时运行。
void applyEnvironmentToRouterOptions(RouterConnectionOptions& options);

// 从扫描结果中删除指定 BSSID。用于排除受控路由器自身信号。
std::size_t removeNetworksByBssid(ScanResult& scan, const std::vector<std::string>& bssids);

// 将路由器 5 GHz 状态转换为评分上下文：
// 1. currentChannel 改为路由器当前信道；
// 2. currentBssid 改为路由器自身 BSSID；
// 3. 排除路由器自身 BSSID，避免把自己当成邻居干扰。
void applyRouterContextForScoring(ScanResult& scan, const RouterStatus& status);

// 高层编排器：读取路由器、扫描网络、套用国别码优先级、评分、可选写回路由器。
// 调用方通常只需要构造 AppRunOptions 并调用 run()。
class AppController {
public:
    AppRunResult run(const AppRunOptions& options) const;
};

} // namespace wifi
