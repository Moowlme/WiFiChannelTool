#include "WiFiTool/Analyzer.h"
#include "WiFiTool/AppController.h"
#include "WiFiTool/Scanner.h"

#include <cassert>
#include <iostream>

int main() {
    // 基础换算测试：如果这些公式出错，后续信道块映射都会失真。
    assert(wifi::channelToFrequencyMHz(36) == 5180);
    assert(wifi::frequencyToChannel(5745) == 149);
    assert(wifi::bandFromFrequency(5745) == wifi::Band::GHz5);

    // 样例环境里 149 和 36/100 都有干扰，干净的 DFS 块应当胜出。
    wifi::ScanResult scan = wifi::makeSampleScan();
    wifi::Analyzer analyzer;
    const auto result = analyzer.analyze(scan);
    assert(!result.scores.empty());
    assert(result.recommendation.block.primaryChannel == 52 ||
           result.recommendation.block.primaryChannel == 116 ||
           result.recommendation.block.primaryChannel == 132);

    // 强信号 80 MHz AP 占用 36 块时，推荐不应继续选择 36。
    wifi::ScanResult clean;
    clean.countryCode = "US";
    clean.networks = {
        {"Busy", "aa", 36, wifi::channelToFrequencyMHz(36), -35, 80, "WPA2"}
    };
    const auto cleanResult = analyzer.analyze(clean);
    assert(!cleanResult.scores.empty());
    assert(cleanResult.recommendation.block.primaryChannel != 36);

    wifi::ScoringWeights heavyInterference;
    heavyInterference.interference = 2.0;
    const auto heavyResult = analyzer.analyze(clean, heavyInterference);
    assert(!heavyResult.scores.empty());
    assert(heavyResult.scores.front().score <= cleanResult.scores.front().score);

    wifi::ScanResult routerScan;
    routerScan.countryCode = "CN";
    routerScan.networks = {
        {"ABC", "ba:58:95:ad:26:93", 149, wifi::channelToFrequencyMHz(149), -35, 80, "WPA2"},
        {"Other", "00:11:22:33:44:66", 36, wifi::channelToFrequencyMHz(36), -42, 80, "WPA2"}
    };
    wifi::RouterStatus routerStatus;
    routerStatus.hasFiveGHzRadio = true;
    routerStatus.fiveGHzRadio.channel = "149";
    routerStatus.managedFiveGHzBssids = {"ba:58:95:ad:26:93"};
    wifi::applyRouterContextForScoring(routerScan, routerStatus);
    assert(routerScan.currentChannel == 149);
    assert(routerScan.networks.size() == 1);
    assert(routerScan.networks.front().ssid == "Other");

    std::cout << "Analyzer tests passed\n";
    return 0;
}
