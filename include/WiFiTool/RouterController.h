#pragma once

#include "WiFiTool/Models.h"

#include <string>
#include <vector>

namespace wifi {

// OpenWrt/GL.iNet 无线射频的关键配置。这里只保留信道规划需要的字段，
// 不读取、不保存也不输出 Wi-Fi 密码。
struct RouterRadio {
    std::string section;
    std::string band;
    std::string channel;
    std::string country;
    std::string htmode;
    std::string disabled;
    std::string hwmode;
};

// 路由器无线状态快照。
struct RouterStatus {
    std::vector<RouterRadio> radios;
    RouterRadio fiveGHzRadio;
    bool hasFiveGHzRadio = false;
    // 受控路由器自己的 5 GHz BSSID。给这台路由器换信道时，应用层会把这些
    // BSSID 从展示和评分里排除，避免把“自己当前信道”误判为外部干扰。
    std::vector<std::string> managedFiveGHzBssids;
    std::vector<std::string> warnings;
};

// SSH 连接配置。Windows 下通常通过 plink.exe 执行 OpenWrt UCI 命令。
struct RouterConnectionOptions {
    std::string host = "192.168.8.1";
    std::string user = "root";
    std::string password;
    // 建议填写 Plink host key，实现非交互式连接并避免误连到未知主机。
    std::string hostKey;
    // 为空时由实现选择默认 plink 路径；相对路径会由配置加载层按 config.ini 目录解析。
    std::string plinkPath;
};

// OpenWrt/GL.iNet 路由器控制器。
// 目前通过 UCI 读取/修改 5 GHz wifi-device 的 channel/country/htmode。
class RouterController {
public:
    explicit RouterController(RouterConnectionOptions options);

    // 读取路由器无线状态。失败时抛出 std::runtime_error；非致命问题写入 warnings。
    RouterStatus readStatus() const;

    // 应用 Analyzer 推荐的主信道，并提交/重载 wireless。
    //
    // recommendation:
    //   Analyzer 产生的推荐项。
    // countryCode:
    //   要写入路由器的国别码。为空时实现尽量保留路由器当前值。
    // statusAfter:
    //   可选输出参数，成功后写入更新后的状态。
    //
    // 返回:
    //   true 表示实际修改并 reload；false 表示路由器当前配置已经匹配，跳过 reload。
    bool applyRecommendation(const ChannelScore& recommendation, const std::string& countryCode, RouterStatus* statusAfter = nullptr) const;

private:
    RouterConnectionOptions options_;

    std::string runUciCommand(const std::string& remoteCommand) const;
    std::string buildPlinkCommand(const std::string& remoteCommand) const;
};

} // namespace wifi
