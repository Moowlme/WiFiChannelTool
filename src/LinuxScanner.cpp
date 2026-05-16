#include "WiFiTool/CommandRunner.h"
#include "WiFiTool/Scanner.h"

#include <algorithm>
#include <regex>
#include <sstream>

namespace wifi {
namespace {

std::vector<std::string> splitColonEscaped(const std::string& line) {
    // nmcli -t 用冒号分隔字段，但字段内部的冒号会用反斜杠转义。
    // BSSID 本身也包含冒号，因此必须按 nmcli 的转义规则拆分，不能直接 split(':')。
    std::vector<std::string> parts;
    std::string current;
    bool escape = false;
    for (char c : line) {
        if (escape) {
            current.push_back(c);
            escape = false;
        } else if (c == '\\') {
            escape = true;
        } else if (c == ':') {
            parts.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    parts.push_back(current);
    return parts;
}

int qualityToDbm(int qualityPercent) {
    // nmcli 默认给出 0-100 的信号质量百分比，不是 RSSI。
    // 这里沿用常见近似公式，供评分层做相对比较。
    const int q = std::max(0, std::min(100, qualityPercent));
    return q / 2 - 100;
}

int parseRateWidth(const std::string& rate) {
    // nmcli 的 RATE 字段不是严格的信道宽度字段，只能做粗略推断。
    // Linux 后续可改用 iw scan 解析 HT/VHT/HE Operation IE，以获得更准确带宽。
    if (rate.find("160") != std::string::npos) return 160;
    if (rate.find("80") != std::string::npos) return 80;
    if (rate.find("40") != std::string::npos) return 40;
    return 20;
}

class LinuxScanner final : public IScanner {
public:
    ScanResult scan() const override {
        ScanResult scan;
        // Linux 上 regulatory domain 通常可以通过 iw reg get 读到。
        scan.countryCode = readCountry();

        // --rescan yes 请求 NetworkManager 刷新扫描，减少读取旧缓存的概率。
        const CommandResult networks = runCommand("nmcli -t -f SSID,BSSID,CHAN,FREQ,SIGNAL,RATE,SECURITY dev wifi list --rescan yes");
        if (networks.exitCode != 0 || networks.output.empty()) {
            scan.warnings.push_back("Unable to collect Linux WLAN data via nmcli. Try running with NetworkManager installed and Wi-Fi enabled.");
            return scan;
        }

        std::istringstream lines(networks.output);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.empty()) {
                continue;
            }
            const auto parts = splitColonEscaped(line);
            if (parts.size() < 7) {
                // 格式异常时跳过该行，保留其它 BSSID 的有效数据。
                continue;
            }
            Network network;
            network.ssid = parts[0];
            network.bssid = parts[1];
            network.channel = safeInt(parts[2]);
            network.frequencyMHz = safeInt(parts[3]);
            network.signalDbm = qualityToDbm(safeInt(parts[4]));
            network.widthMHz = parseRateWidth(parts[5]);
            network.security = parts[6];
            if (network.channel == 0 && network.frequencyMHz != 0) {
                // 有些平台可能缺 channel，但有 frequency；统一补齐 channel 便于分析器映射信道块。
                network.channel = frequencyToChannel(network.frequencyMHz);
            }
            scan.networks.push_back(network);
        }

        return scan;
    }

private:
    static int safeInt(const std::string& value) {
        // 系统命令输出不可靠，数字解析失败时返回 0，让上层走降级逻辑。
        try {
            return std::stoi(value);
        } catch (...) {
            return 0;
        }
    }

    static std::string readCountry() {
        // iw reg get 常见输出形如：country CN: DFS-FCC
        const CommandResult reg = runCommand("iw reg get");
        std::smatch match;
        if (std::regex_search(reg.output, match, std::regex(R"(country\s+([A-Z0-9]{2}):)", std::regex::icase))) {
            return match[1].str();
        }
        return "UNKNOWN";
    }
};

} // namespace

std::unique_ptr<IScanner> createLinuxScanner() {
    return std::make_unique<LinuxScanner>();
}

} // namespace wifi
