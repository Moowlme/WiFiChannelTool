#include "WiFiTool/AppController.h"

#include "WiFiTool/JsonLite.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace wifi {
namespace {

std::string trim(const std::string& value) {
    const auto begin = std::find_if_not(value.begin(), value.end(), [](unsigned char c) {
        return std::isspace(c);
    });
    const auto end = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) {
        return std::isspace(c);
    }).base();
    return begin < end ? std::string(begin, end) : std::string();
}

std::string toAsciiLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string stripOptionalQuotes(std::string value) {
    value = trim(value);
    if (value.size() >= 2 &&
        ((value.front() == '\'' && value.back() == '\'') ||
         (value.front() == '"' && value.back() == '"'))) {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

std::optional<bool> parseBoolValue(const std::string& rawValue) {
    const std::string value = toAsciiLower(stripOptionalQuotes(rawValue));
    if (value == "1" || value == "true" || value == "yes" || value == "on") {
        return true;
    }
    if (value == "0" || value == "false" || value == "no" || value == "off") {
        return false;
    }
    return std::nullopt;
}

std::optional<double> parseWeightValue(const std::string& rawValue) {
    const std::string value = stripOptionalQuotes(rawValue);
    try {
        std::size_t consumed = 0;
        const double parsed = std::stod(value, &consumed);
        if (consumed == value.size() && std::isfinite(parsed) && parsed >= 0.0) {
            return parsed;
        }
    } catch (...) {
    }
    return std::nullopt;
}

bool isUnknownCountryCode(const std::string& country) {
    const std::string normalized = toAsciiLower(trim(country));
    return normalized.empty() || normalized == "00" || normalized == "unknown";
}

std::string envOrEmpty(const char* name) {
    const char* value = std::getenv(name);
    return value == nullptr ? std::string() : std::string(value);
}

std::filesystem::path normalizedPath(const std::filesystem::path& path) {
    try {
        return std::filesystem::absolute(path).lexically_normal();
    } catch (...) {
        return path.lexically_normal();
    }
}

bool samePath(const std::filesystem::path& lhs, const std::filesystem::path& rhs) {
    return normalizedPath(lhs).string() == normalizedPath(rhs).string();
}

LocalConfig loadConfigFile(const std::filesystem::path& path) {
    LocalConfig config;
    std::ifstream input(path);
    if (!input) {
        return config;
    }

    config.loaded = true;
    config.path = path;

    std::string line;
    bool firstLine = true;
    while (std::getline(input, line)) {
        if (firstLine && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        firstLine = false;

        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            continue;
        }

        const auto equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }

        const std::string key = toAsciiLower(trim(line.substr(0, equals)));
        const std::string value = stripOptionalQuotes(line.substr(equals + 1));

        if (key == "router_ip" || key == "router_host" || key == "host" || key == "ip") {
            config.routerHost = value;
        } else if (key == "router_user" || key == "user") {
            config.routerUser = value;
        } else if (key == "router_password" || key == "password") {
            config.routerPassword = value;
        } else if (key == "router_hostkey" || key == "hostkey") {
            config.routerHostKey = value;
        } else if (key == "plink_path" || key == "plink") {
            config.plinkPath = value;
        } else if (key == "country_code" || key == "country" || key == "country_override") {
            config.countryCode = value;
        } else if (key == "auto_apply") {
            config.autoApply = parseBoolValue(value);
        } else if (key == "weight_interference" || key == "interference_weight") {
            if (const auto parsed = parseWeightValue(value)) config.scoringWeights.interference = *parsed;
        } else if (key == "weight_density" || key == "density_weight") {
            if (const auto parsed = parseWeightValue(value)) config.scoringWeights.density = *parsed;
        } else if (key == "weight_strong_signal" || key == "strong_signal_weight") {
            if (const auto parsed = parseWeightValue(value)) config.scoringWeights.strongSignal = *parsed;
        } else if (key == "weight_dfs" || key == "dfs_weight") {
            if (const auto parsed = parseWeightValue(value)) config.scoringWeights.dfs = *parsed;
        } else if (key == "weight_regulatory" || key == "regulatory_weight") {
            if (const auto parsed = parseWeightValue(value)) config.scoringWeights.regulatory = *parsed;
        } else if (key == "weight_stability" || key == "stability_weight") {
            if (const auto parsed = parseWeightValue(value)) config.scoringWeights.stability = *parsed;
        }
    }

    return config;
}

int parsePositiveInt(const std::string& value) {
    try {
        std::size_t consumed = 0;
        const int parsed = std::stoi(value, &consumed);
        return consumed == value.size() && parsed > 0 ? parsed : 0;
    } catch (...) {
        return 0;
    }
}

std::string bssidKey(const std::string& value) {
    std::string key;
    for (unsigned char c : value) {
        if (std::isxdigit(c)) {
            key += static_cast<char>(std::tolower(c));
        }
    }
    return key;
}

} // namespace

LocalConfig loadLocalConfig(const char* argv0) {
    std::vector<std::filesystem::path> candidates;
    candidates.push_back(std::filesystem::current_path() / "config.ini");

    if (argv0 != nullptr && std::string(argv0).size() > 0) {
        const auto executablePath = normalizedPath(argv0);
        const auto executableDir = executablePath.parent_path();
        if (!executableDir.empty()) {
            const auto besideExecutable = executableDir / "config.ini";
            if (!samePath(candidates.front(), besideExecutable)) {
                candidates.push_back(besideExecutable);
            }
        }
    }

    for (const auto& candidate : candidates) {
        auto config = loadConfigFile(candidate);
        if (config.loaded) {
            return config;
        }
    }
    return {};
}

void applyConfigToRouterOptions(const LocalConfig& config, RouterConnectionOptions& options) {
    if (!config.loaded) {
        return;
    }
    if (config.routerHost) {
        options.host = *config.routerHost;
    }
    if (config.routerUser) {
        options.user = *config.routerUser;
    }
    if (config.routerPassword) {
        options.password = *config.routerPassword;
    }
    if (config.routerHostKey) {
        options.hostKey = *config.routerHostKey;
    }
    if (config.plinkPath) {
        std::filesystem::path plink = *config.plinkPath;
        if (plink.is_relative()) {
            plink = config.path.parent_path() / plink;
        }
        options.plinkPath = plink.lexically_normal().string();
    }
}

void applyEnvironmentToRouterOptions(RouterConnectionOptions& options) {
    const auto password = envOrEmpty("WIFI_ROUTER_PASSWORD");
    const auto hostKey = envOrEmpty("WIFI_ROUTER_HOSTKEY");
    const auto plinkPath = envOrEmpty("WIFI_PLINK_PATH");
    if (!password.empty()) {
        options.password = password;
    }
    if (!hostKey.empty()) {
        options.hostKey = hostKey;
    }
    if (!plinkPath.empty()) {
        options.plinkPath = plinkPath;
    }
}

std::size_t removeNetworksByBssid(ScanResult& scan, const std::vector<std::string>& bssids) {
    std::set<std::string> blocked;
    for (const auto& bssid : bssids) {
        const auto key = bssidKey(bssid);
        if (!key.empty()) {
            blocked.insert(key);
        }
    }
    if (blocked.empty()) {
        return 0;
    }

    const auto before = scan.networks.size();
    scan.networks.erase(std::remove_if(scan.networks.begin(), scan.networks.end(),
        [&](const Network& network) {
            return blocked.count(bssidKey(network.bssid)) != 0;
        }), scan.networks.end());
    return before - scan.networks.size();
}

void applyRouterContextForScoring(ScanResult& scan, const RouterStatus& status) {
    if (!status.hasFiveGHzRadio) {
        return;
    }

    const int routerChannel = parsePositiveInt(status.fiveGHzRadio.channel);
    if (routerChannel > 0) {
        scan.currentChannel = routerChannel;
    }
    if (!status.managedFiveGHzBssids.empty()) {
        scan.currentBssid = status.managedFiveGHzBssids.front();
    }

    const auto removed = removeNetworksByBssid(scan, status.managedFiveGHzBssids);
    if (removed > 0) {
        scan.warnings.push_back("Excluded " + std::to_string(removed) +
            " managed router 5 GHz BSSID(s) from scoring, because this run is choosing a channel for that router.");
    }
}

AppRunResult AppController::run(const AppRunOptions& options) const {
    AppRunResult result;

    std::optional<RouterStatus> routerBefore;
    std::unique_ptr<RouterController> router;
    if (options.readRouter || options.applyRouter) {
        if (options.router.password.empty()) {
            throw std::runtime_error("Router password is required.");
        }
        router = std::make_unique<RouterController>(options.router);
        routerBefore = router->readStatus();
        result.routerBefore = routerBefore;
    }

    if (options.useSampleScan) {
        result.scan = makeSampleScan();
    } else if (!options.inputJsonPath.empty()) {
        result.scan = parseScanJson(loadTextFile(options.inputJsonPath));
    } else {
        const auto scanner = createPlatformScanner();
        if (!scanner) {
            throw std::runtime_error("Unsupported platform scanner.");
        }
        result.scan = scanner->scan();
    }

    if (!options.countryOverride.empty()) {
        result.scan.countryCode = options.countryOverride;
    } else if (routerBefore && routerBefore->hasFiveGHzRadio &&
               !routerBefore->fiveGHzRadio.country.empty()) {
        result.scan.countryCode = routerBefore->fiveGHzRadio.country;
    } else if (isUnknownCountryCode(result.scan.countryCode)) {
        result.scan.countryCode = "CN";
    }

    result.displayScan = result.scan;
    if (routerBefore) {
        result.hiddenManagedBssids = removeNetworksByBssid(result.displayScan, routerBefore->managedFiveGHzBssids);
    }

    result.analysisScan = result.scan;
    if (routerBefore) {
        applyRouterContextForScoring(result.analysisScan, *routerBefore);
    }

    Analyzer analyzer;
    result.analysis = analyzer.analyze(result.analysisScan, options.scoringWeights);

    if (options.applyRouter) {
        if (!router || result.analysis.scores.empty()) {
            throw std::runtime_error("Cannot apply router channel: no recommendation available.");
        }
        RouterStatus after;
        result.routerChanged = router->applyRecommendation(result.analysis.recommendation, result.scan.countryCode, &after);
        result.routerAfter = after;
    }

    return result;
}

} // namespace wifi
