#pragma once

#include "WiFiTool/Models.h"

#include <string>
#include <vector>

namespace wifi {

// OpenWrt/GL.iNet 无线设备的关键配置。
// 只保留信道规划需要的字段，刻意不保存/输出 Wi-Fi 密码等敏感信息。
struct RouterRadio {
    std::string section;
    std::string band;
    std::string channel;
    std::string country;
    std::string htmode;
    std::string disabled;
    std::string hwmode;
};

struct RouterStatus {
    std::vector<RouterRadio> radios;
    RouterRadio fiveGHzRadio;
    bool hasFiveGHzRadio = false;
    // 当前受控路由器自己的 5 GHz BSSID。给这台路由器选信道时需要从干扰评分中排除，
    // 否则会把“自己当前所在信道”误判为邻居占用，造成反复换信道。
    std::vector<std::string> managedFiveGHzBssids;
    std::vector<std::string> warnings;
};

struct RouterConnectionOptions {
    std::string host = "192.168.8.1";
    std::string user = "root";
    std::string password;
    std::string hostKey;
    std::string plinkPath;
};

class RouterController {
public:
    explicit RouterController(RouterConnectionOptions options);

    RouterStatus readStatus() const;
    bool applyRecommendation(const ChannelScore& recommendation, const std::string& countryCode, RouterStatus* statusAfter = nullptr) const;

private:
    RouterConnectionOptions options_;

    std::string runUciCommand(const std::string& remoteCommand) const;
    std::string buildPlinkCommand(const std::string& remoteCommand) const;
};

} // namespace wifi
