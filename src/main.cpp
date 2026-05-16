#include "WiFiTool/AppController.h"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <conio.h>
#endif

namespace {

void printUsage() {
    std::cout << "Usage: wifi-channel-tool [--sample] [--input scan.json] [--country CC] [--no-pause]\n"
              << "       wifi-channel-tool --router-read [--router-host IP] [--router-user root] [--router-password PASS]\n"
              << "       wifi-channel-tool --router-apply [--country CC] [--router-host IP] [--router-password PASS]\n"
              << "\n"
              << "If config.ini exists beside the exe or in the current directory, running without a mode\n"
              << "will read the router, scan Wi-Fi, recommend a channel, and apply it by default.\n";
}

void waitBeforeExit(bool enabled) {
    if (!enabled) {
        return;
    }

#ifdef _WIN32
    std::cout << "\nPress any key to exit, or wait 10 seconds to close automatically...\n";
    for (int i = 0; i < 100; ++i) {
        if (_kbhit()) {
            (void)_getch();
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
#else
    (void)enabled;
#endif
}

void printScanSummary(const wifi::ScanResult& scan) {
    std::cout << "Detected country: " << (scan.countryCode.empty() ? "UNKNOWN" : scan.countryCode) << "\n";
    std::cout << "Requested bandwidth: " << scan.requestedBandwidthMHz << " MHz\n";
    if (scan.currentChannel != 0) {
        std::cout << "Current channel: " << scan.currentChannel << "\n";
    }
    if (!scan.currentSsid.empty()) {
        std::cout << "Current SSID: " << scan.currentSsid << "\n";
    }
    if (!scan.currentBssid.empty()) {
        std::cout << "Current BSSID: " << scan.currentBssid << "\n";
    }
    std::cout << "Networks detected: " << scan.networks.size() << "\n\n";

    std::cout << "Nearby networks\n";
    std::cout << "  " << std::left << std::setw(24) << "SSID"
              << std::setw(20) << "BSSID"
              << std::setw(8) << "Ch"
              << std::setw(10) << "Band"
              << std::setw(10) << "Signal"
              << std::setw(8) << "Width"
              << "Security\n";
    for (const auto& network : scan.networks) {
        const int freq = network.frequencyMHz > 0 ? network.frequencyMHz : wifi::channelToFrequencyMHz(network.channel);
        std::cout << "  " << std::left << std::setw(24) << (network.ssid.empty() ? "<hidden>" : network.ssid.substr(0, 23))
                  << std::setw(20) << (network.bssid.empty() ? "-" : network.bssid)
                  << std::setw(8) << network.channel
                  << std::setw(10) << wifi::bandName(wifi::bandFromFrequency(freq))
                  << std::setw(10) << (std::to_string(network.signalDbm) + " dBm")
                  << std::setw(8) << (std::to_string(network.widthMHz) + "M")
                  << network.security << "\n";
    }
    std::cout << "\n";
}

void printAnalysis(const wifi::AnalysisResult& analysis) {
    std::cout << "80 MHz candidate ranking\n";
    std::cout << "  " << std::left << std::setw(10) << "Primary"
              << std::setw(10) << "Center"
              << std::setw(10) << "DFS"
              << std::setw(12) << "Score"
              << std::setw(12) << "Overlap"
              << std::setw(12) << "Load"
              << std::setw(12) << "Risk"
              << "Note\n";

    for (const auto& score : analysis.scores) {
        const double loadPenalty = score.interferencePenalty + score.densityPenalty + score.strongSignalPenalty;
        const double riskPenalty = score.dfsPenalty + score.regulatoryPenalty;
        std::cout << "  " << std::left << std::setw(10) << score.block.primaryChannel
                  << std::setw(10) << score.block.centerChannel
                  << std::setw(10) << (score.block.dfs ? "yes" : "no")
                  << std::setw(12) << std::fixed << std::setprecision(1) << score.score
                  << std::setw(12) << score.overlappingNetworks
                  << std::setw(12) << loadPenalty
                  << std::setw(12) << riskPenalty
                  << score.block.note << "\n";
    }

    std::cout << "\nRecommendation\n";
    if (analysis.scores.empty()) {
        std::cout << "  No recommendation available.\n";
        return;
    }

    const auto& rec = analysis.recommendation;
    std::cout << "  Use primary channel " << rec.block.primaryChannel
              << " with 80 MHz center channel " << rec.block.centerChannel
              << " (" << rec.block.centerFrequencyMHz << " MHz).\n";
    std::cout << "  DFS: " << (rec.block.dfs ? "yes" : "no")
              << ", estimated score: " << std::fixed << std::setprecision(1) << rec.score << "\n";
    for (const auto& reason : rec.reasons) {
        std::cout << "  - " << reason << "\n";
    }
}

void printRouterStatus(const wifi::RouterStatus& status) {
    std::cout << "\nRouter wireless radios\n";
    std::cout << "  " << std::left << std::setw(14) << "Section"
              << std::setw(8) << "Band"
              << std::setw(10) << "Channel"
              << std::setw(10) << "Country"
              << std::setw(10) << "HTMode"
              << "Disabled\n";
    for (const auto& radio : status.radios) {
        std::cout << "  " << std::left << std::setw(14) << radio.section
                  << std::setw(8) << (radio.band.empty() ? "-" : radio.band)
                  << std::setw(10) << (radio.channel.empty() ? "-" : radio.channel)
                  << std::setw(10) << (radio.country.empty() ? "-" : radio.country)
                  << std::setw(10) << (radio.htmode.empty() ? "-" : radio.htmode)
                  << (radio.disabled.empty() ? "-" : radio.disabled) << "\n";
    }

    if (status.hasFiveGHzRadio) {
        const auto& radio = status.fiveGHzRadio;
        std::cout << "  Selected 5 GHz radio: " << radio.section
                  << ", channel=" << (radio.channel.empty() ? "-" : radio.channel)
                  << ", country=" << (radio.country.empty() ? "-" : radio.country)
                  << ", htmode=" << (radio.htmode.empty() ? "-" : radio.htmode) << "\n";
    }
    if (!status.managedFiveGHzBssids.empty()) {
        std::cout << "  Managed 5 GHz BSSID(s): ";
        for (std::size_t i = 0; i < status.managedFiveGHzBssids.size(); ++i) {
            if (i != 0) {
                std::cout << ", ";
            }
            std::cout << status.managedFiveGHzBssids[i];
        }
        std::cout << "\n";
    }
    for (const auto& warning : status.warnings) {
        std::cout << "  Warning: " << warning << "\n";
    }
}

void printRouterContext(const wifi::AppRunResult& result) {
    if (!result.routerBefore || !result.routerBefore->hasFiveGHzRadio) {
        return;
    }
    std::cout << "\nScoring context\n";
    std::cout << "  Country source: router (" << (result.analysisScan.countryCode.empty() ? "UNKNOWN" : result.analysisScan.countryCode) << ")\n";
    std::cout << "  Router current 5 GHz channel: "
              << (result.routerBefore->fiveGHzRadio.channel.empty() ? "-" : result.routerBefore->fiveGHzRadio.channel) << "\n";
    if (!result.routerBefore->managedFiveGHzBssids.empty()) {
        std::cout << "  Router self BSSID exclusion: enabled\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    bool pauseBeforeExit = true;
    try {
        const auto config = wifi::loadLocalConfig(argc > 0 ? argv[0] : nullptr);

        wifi::AppRunOptions options;
        wifi::applyConfigToRouterOptions(config, options.router);
        wifi::applyEnvironmentToRouterOptions(options.router);
        options.scoringWeights = config.scoringWeights;
        if (config.countryCode) {
            options.countryOverride = *config.countryCode;
        }

        std::vector<std::string> modeArgs;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            auto requireValue = [&](const char* name) -> std::string {
                if (i + 1 >= argc) {
                    throw std::runtime_error(std::string("Missing value for ") + name);
                }
                return argv[++i];
            };

            if (arg == "--no-pause") {
                pauseBeforeExit = false;
            } else if (arg == "--router-read") {
                options.readRouter = true;
            } else if (arg == "--router-apply") {
                options.applyRouter = true;
            } else if (arg == "--country") {
                options.countryOverride = requireValue("--country");
            } else if (arg == "--router-host") {
                options.router.host = requireValue("--router-host");
            } else if (arg == "--router-user") {
                options.router.user = requireValue("--router-user");
            } else if (arg == "--router-password") {
                options.router.password = requireValue("--router-password");
            } else if (arg == "--router-hostkey") {
                options.router.hostKey = requireValue("--router-hostkey");
            } else if (arg == "--plink") {
                options.router.plinkPath = requireValue("--plink");
            } else {
                modeArgs.push_back(arg);
            }
        }

        if (modeArgs.empty()) {
            if (!options.readRouter && !options.applyRouter && config.loaded && config.autoApply.value_or(true)) {
                options.applyRouter = true;
            }
        } else if (modeArgs.size() == 1 && modeArgs[0] == "--sample") {
            options.useSampleScan = true;
        } else if (modeArgs.size() == 2 && modeArgs[0] == "--input") {
            options.inputJsonPath = modeArgs[1];
        } else {
            printUsage();
            waitBeforeExit(pauseBeforeExit);
            return 2;
        }

        if (config.loaded) {
            std::cout << "Loaded config: " << config.path.string() << "\n";
        }
        if (options.readRouter || options.applyRouter) {
            std::cout << "Reading router configuration from " << options.router.host << "...\n";
        }
        if (!options.useSampleScan && options.inputJsonPath.empty()) {
            std::cout << "\nScanning nearby Wi-Fi networks...\n";
        }

        wifi::AppController controller;
        const auto result = controller.run(options);

        if (result.routerBefore) {
            printRouterStatus(*result.routerBefore);
        }
        if (result.hiddenManagedBssids > 0) {
            std::cout << "Hidden " << result.hiddenManagedBssids
                      << " managed router 5 GHz BSSID(s) from nearby-network display; router state is authoritative.\n";
        }
        printScanSummary(result.displayScan);
        printRouterContext(result);
        printAnalysis(result.analysis);

        if (options.applyRouter) {
            std::cout << "\nRouter channel update "
                      << (result.routerChanged ? "applied" : "skipped; already matched target") << ".\n";
            if (!result.analysis.scores.empty()) {
                std::cout << "  Target primary channel: " << result.analysis.recommendation.block.primaryChannel << "\n";
            }
            std::cout << "  Target country: "
                      << (result.scan.countryCode.empty() ? "router-current" : result.scan.countryCode) << "\n";
            if (result.routerAfter) {
                printRouterStatus(*result.routerAfter);
            }
        }

        if (!result.analysis.warnings.empty()) {
            std::cout << "\nWarnings\n";
            for (const auto& warning : result.analysis.warnings) {
                std::cout << "  - " << warning << "\n";
            }
        }

        waitBeforeExit(pauseBeforeExit);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        waitBeforeExit(pauseBeforeExit);
        return 1;
    }
}
