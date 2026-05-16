#include "WiFiTool/Scanner.h"

namespace wifi {

// 平台扫描器的实现放在各自 cpp 中，Factory 只负责按编译平台选择。
std::unique_ptr<IScanner> createWindowsScanner();
std::unique_ptr<IScanner> createLinuxScanner();

std::unique_ptr<IScanner> createPlatformScanner() {
#ifdef _WIN32
    return createWindowsScanner();
#elif defined(__linux__)
    return createLinuxScanner();
#else
    return nullptr;
#endif
}

ScanResult makeSampleScan() {
    // 固定样例覆盖 2.4 GHz、5 GHz、DFS、强干扰和当前连接信息。
    // 它用于 --sample 输出演示，也用于 Analyzer 单元测试。
    ScanResult scan;
    scan.countryCode = "US";
    scan.currentSsid = "Home-5G";
    scan.currentBssid = "00:11:22:33:44:55";
    scan.currentChannel = 149;
    scan.networks = {
        {"Home-5G", "00:11:22:33:44:55", 149, channelToFrequencyMHz(149), -43, 80, "WPA2"},
        {"Neighbor-A", "10:11:22:33:44:55", 36, channelToFrequencyMHz(36), -67, 80, "WPA2"},
        {"Neighbor-B", "20:11:22:33:44:55", 44, channelToFrequencyMHz(44), -72, 40, "WPA2"},
        {"Office", "30:11:22:33:44:55", 100, channelToFrequencyMHz(100), -59, 80, "WPA3"},
        {"Legacy", "40:11:22:33:44:55", 6, channelToFrequencyMHz(6), -38, 20, "WPA2"}
    };
    return scan;
}

} // namespace wifi
