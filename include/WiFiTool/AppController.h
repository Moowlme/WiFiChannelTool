#pragma once

#include "WiFiTool/Analyzer.h"
#include "WiFiTool/RouterController.h"
#include "WiFiTool/Scanner.h"

#include <filesystem>
#include <optional>
#include <string>

namespace wifi {

// 本地配置文件内容。config.ini 只保存路由器连接信息和自动执行开关，
// 不保存扫描结果，避免把现场环境和密码混在一起。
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

// 一次应用层运行请求。CLI 和 Qt UI 都通过这个结构调用核心流程，
// 这样扫描、评分、路由器控制不会在两个入口里各写一遍。
struct AppRunOptions {
    bool useSampleScan = false;
    std::string inputJsonPath;
    std::string countryOverride;
    bool readRouter = false;
    bool applyRouter = false;
    RouterConnectionOptions router;
    ScoringWeights scoringWeights;
};

struct AppRunResult {
    ScanResult scan;
    ScanResult displayScan;
    ScanResult analysisScan;
    AnalysisResult analysis;
    std::optional<RouterStatus> routerBefore;
    std::optional<RouterStatus> routerAfter;
    bool routerChanged = false;
    std::size_t hiddenManagedBssids = 0;
};

LocalConfig loadLocalConfig(const char* argv0);
void applyConfigToRouterOptions(const LocalConfig& config, RouterConnectionOptions& options);
void applyEnvironmentToRouterOptions(RouterConnectionOptions& options);

// 从扫描结果中删除指定 BSSID。自动配置路由器时用来排除目标路由器自身信号。
std::size_t removeNetworksByBssid(ScanResult& scan, const std::vector<std::string>& bssids);

// 将路由器当前 5 GHz 状态转化为评分上下文：
// 1. currentChannel 改为路由器当前信道；
// 2. currentBssid 改为路由器自身 BSSID；
// 3. 排除路由器自身 BSSID，避免把自己当成邻居干扰。
void applyRouterContextForScoring(ScanResult& scan, const RouterStatus& status);

class AppController {
public:
    AppRunResult run(const AppRunOptions& options) const;
};

} // namespace wifi
