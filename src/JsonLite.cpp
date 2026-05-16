#include "WiFiTool/JsonLite.h"

#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace wifi {
namespace {

std::string matchString(const std::string& text, const std::string& key, const std::string& fallback = {}) {
    // 这是项目自用的极简解析器，只匹配 "key": "value" 这种简单字段。
    // 离线样例格式固定，因此不引入第三方 JSON 依赖。
    const std::regex pattern("\"" + key + "\"\\s*:\\s*\"([^\"]*)\"");
    std::smatch match;
    return std::regex_search(text, match, pattern) ? match[1].str() : fallback;
}

int matchInt(const std::string& text, const std::string& key, int fallback = 0) {
    // 匹配整数值字段，例如 channel、signalDbm、widthMHz。
    const std::regex pattern("\"" + key + "\"\\s*:\\s*(-?\\d+)");
    std::smatch match;
    return std::regex_search(text, match, pattern) ? std::stoi(match[1].str()) : fallback;
}

} // namespace

std::string loadTextFile(const std::string& path) {
    // --input 入口使用；读取失败时抛异常，main 会统一打印 Error。
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("Unable to open input file: " + path);
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

ScanResult parseScanJson(const std::string& text) {
    // 支持 README 中定义的 scan.json 结构，便于复现某次扫描和测试评分算法。
    ScanResult result;
    result.countryCode = matchString(text, "country");
    result.currentChannel = matchInt(text, "currentChannel", 0);
    result.requestedBandwidthMHz = matchInt(text, "requestedBandwidthMHz", 80);

    const auto networksPos = text.find("\"networks\"");
    if (networksPos == std::string::npos) {
        // 没有 networks 数组也允许返回空扫描结果，方便只测试元数据。
        return result;
    }

    const auto arrayStart = text.find('[', networksPos);
    const auto arrayEnd = text.find(']', arrayStart);
    if (arrayStart == std::string::npos || arrayEnd == std::string::npos) {
        throw std::runtime_error("Invalid networks array in JSON input.");
    }

    const std::string arrayText = text.substr(arrayStart + 1, arrayEnd - arrayStart - 1);
    std::regex objectPattern("\\{([^}]*)\\}");
    auto begin = std::sregex_iterator(arrayText.begin(), arrayText.end(), objectPattern);
    auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        // 每个对象解析成一个 BSSID。缺失字段使用 Network 默认值。
        const std::string object = (*it)[1].str();
        Network network;
        network.ssid = matchString(object, "ssid");
        network.bssid = matchString(object, "bssid");
        network.channel = matchInt(object, "channel", 0);
        network.frequencyMHz = matchInt(object, "frequencyMHz", 0);
        network.signalDbm = matchInt(object, "signalDbm", -100);
        network.widthMHz = matchInt(object, "widthMHz", 20);
        network.security = matchString(object, "security");
        result.networks.push_back(network);
    }

    return result;
}

} // namespace wifi
