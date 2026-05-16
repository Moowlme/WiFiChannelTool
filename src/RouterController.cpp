#include "WiFiTool/RouterController.h"

#include "WiFiTool/CommandRunner.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace wifi {
namespace {

struct WirelessIface {
    std::string section;
    std::string device;
    std::string mode;
    std::string macaddr;
};

struct WirelessConfig {
    std::map<std::string, RouterRadio> radios;
    std::vector<WirelessIface> ifaces;
};

std::string trim(const std::string& value) {
    const auto begin = std::find_if_not(value.begin(), value.end(), [](unsigned char c) {
        return std::isspace(c);
    });
    const auto end = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) {
        return std::isspace(c);
    }).base();
    return begin < end ? std::string(begin, end) : std::string();
}

std::string stripQuotes(std::string value) {
    value = trim(value);
    if (value.size() >= 2 &&
        ((value.front() == '\'' && value.back() == '\'') ||
         (value.front() == '"' && value.back() == '"'))) {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

std::string shellQuote(const std::string& value) {
    std::string quoted = "\"";
    for (char c : value) {
        if (c == '"') {
            quoted += "\\\"";
        } else {
            quoted += c;
        }
    }
    quoted += "\"";
    return quoted;
}

std::string quoteOnlyWhenNeeded(const std::string& value) {
    if (value.find_first_of(" \t\"") == std::string::npos) {
        return value;
    }
    return shellQuote(value);
}

std::string normalizeMacAddress(std::string value) {
    std::string hexOnly;
    for (unsigned char c : value) {
        if (std::isxdigit(c)) {
            hexOnly += static_cast<char>(std::tolower(c));
        }
    }

    if (hexOnly.size() != 12) {
        return trim(value);
    }

    std::string normalized;
    for (std::size_t i = 0; i < hexOnly.size(); ++i) {
        if (i != 0 && i % 2 == 0) {
            normalized += ':';
        }
        normalized += hexOnly[i];
    }
    return normalized;
}

std::string singleQuoteForRemote(const std::string& value) {
    std::string quoted = "'";
    for (char c : value) {
        if (c == '\'') {
            quoted += "'\"'\"'";
        } else {
            quoted += c;
        }
    }
    quoted += "'";
    return quoted;
}

std::string findPlink(const std::string& explicitPath) {
    if (!explicitPath.empty()) {
        return explicitPath;
    }

#ifdef _WIN32
    const std::filesystem::path localTool = std::filesystem::current_path() / "tools" / "plink.exe";
    if (std::filesystem::exists(localTool)) {
        return localTool.string();
    }
    return "plink.exe";
#else
    return "ssh";
#endif
}

bool isFiveGHzRadio(const RouterRadio& radio) {
    if (radio.band == "5g" || radio.hwmode == "11a") {
        return true;
    }
    try {
        return std::stoi(radio.channel) > 14;
    } catch (...) {
        return false;
    }
}

std::string htmodeFor80MHz(const std::string& currentHtmode) {
    if (currentHtmode.find("HE") == 0) {
        return "HE80";
    }
    if (currentHtmode.find("VHT") == 0) {
        return "VHT80";
    }
    return currentHtmode.empty() ? "HE80" : currentHtmode;
}

WirelessConfig parseWirelessUci(const std::string& text) {
    WirelessConfig config;
    std::map<std::string, std::string> sectionTypes;
    std::map<std::string, WirelessIface> ifacesBySection;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        line = trim(line);
        if (line.rfind("wireless.", 0) != 0) {
            continue;
        }

        const auto equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }

        const std::string left = line.substr(0, equals);
        const std::string value = stripQuotes(line.substr(equals + 1));
        const std::string prefix = "wireless.";
        const std::string path = left.substr(prefix.size());
        const auto dot = path.find('.');
        if (dot == std::string::npos) {
            sectionTypes[path] = value;
            if (value == "wifi-device") {
                auto& radio = config.radios[path];
                radio.section = path;
            } else if (value == "wifi-iface") {
                auto& iface = ifacesBySection[path];
                iface.section = path;
            }
            continue;
        }

        const std::string section = path.substr(0, dot);
        const std::string option = path.substr(dot + 1);
        auto& radio = config.radios[section];
        radio.section = section;
        if (option == "band") radio.band = value;
        else if (option == "channel") radio.channel = value;
        else if (option == "country") radio.country = value;
        else if (option == "htmode") radio.htmode = value;
        else if (option == "disabled") radio.disabled = value;
        else if (option == "hwmode") radio.hwmode = value;

        auto& iface = ifacesBySection[section];
        iface.section = section;
        if (option == "device") iface.device = value;
        else if (option == "mode") iface.mode = value;
        else if (option == "macaddr" || option == "bssid") iface.macaddr = normalizeMacAddress(value);
    }

    for (auto it = config.radios.begin(); it != config.radios.end(); ) {
        if (sectionTypes[it->first] != "wifi-device") {
            it = config.radios.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto& [section, iface] : ifacesBySection) {
        if (sectionTypes[section] == "wifi-iface") {
            config.ifaces.push_back(iface);
        }
    }
    return config;
}

} // namespace

RouterController::RouterController(RouterConnectionOptions options)
    : options_(std::move(options)) {}

RouterStatus RouterController::readStatus() const {
    RouterStatus status;
    const std::string output = runUciCommand("uci -q show wireless");
    const auto config = parseWirelessUci(output);
    std::set<std::string> fiveGHzSections;
    for (const auto& [_, radio] : config.radios) {
        if (radio.section.empty()) {
            continue;
        }
        status.radios.push_back(radio);
        if (isFiveGHzRadio(radio)) {
            fiveGHzSections.insert(radio.section);
        }
        if (!status.hasFiveGHzRadio && fiveGHzSections.count(radio.section) != 0) {
            status.fiveGHzRadio = radio;
            status.hasFiveGHzRadio = true;
        }
    }

    std::set<std::string> seenBssids;
    for (const auto& iface : config.ifaces) {
        if (fiveGHzSections.count(iface.device) == 0) {
            continue;
        }
        if (!iface.mode.empty() && iface.mode != "ap") {
            continue;
        }
        if (iface.macaddr.empty()) {
            continue;
        }
        if (seenBssids.insert(iface.macaddr).second) {
            status.managedFiveGHzBssids.push_back(iface.macaddr);
        }
    }

    if (!status.hasFiveGHzRadio) {
        status.warnings.push_back("No 5 GHz OpenWrt wireless radio was found.");
    }
    if (status.hasFiveGHzRadio && status.managedFiveGHzBssids.empty()) {
        status.warnings.push_back("No managed 5 GHz BSSID was found in router wireless config; router self-interference cannot be excluded precisely.");
    }
    return status;
}

bool RouterController::applyRecommendation(const ChannelScore& recommendation, const std::string& countryCode, RouterStatus* statusAfter) const {
    const RouterStatus before = readStatus();
    if (!before.hasFiveGHzRadio) {
        throw std::runtime_error("Cannot apply channel: no 5 GHz radio found on router.");
    }

    const auto& radio = before.fiveGHzRadio;
    const std::string targetCountry = countryCode.empty() || countryCode == "UNKNOWN" ? radio.country : countryCode;
    const std::string targetChannel = std::to_string(recommendation.block.primaryChannel);
    const std::string targetHtmode = htmodeFor80MHz(radio.htmode);

    if (radio.channel == targetChannel && radio.country == targetCountry && radio.htmode == targetHtmode) {
        if (statusAfter != nullptr) {
            *statusAfter = before;
        }
        return false;
    }

    std::ostringstream remote;
    remote << "uci set wireless." << radio.section << ".country=" << singleQuoteForRemote(targetCountry) << "; "
           << "uci set wireless." << radio.section << ".channel=" << singleQuoteForRemote(targetChannel) << "; "
           << "uci set wireless." << radio.section << ".htmode=" << singleQuoteForRemote(targetHtmode) << "; "
           << "uci commit wireless; wifi reload";

    runUciCommand(remote.str());

    if (statusAfter != nullptr) {
        *statusAfter = readStatus();
    }
    return true;
}

std::string RouterController::runUciCommand(const std::string& remoteCommand) const {
    if (options_.password.empty()) {
        throw std::runtime_error("Router password is required. Use --router-password or WIFI_ROUTER_PASSWORD.");
    }
    const CommandResult result = runCommand(buildPlinkCommand(remoteCommand));
    if (result.exitCode != 0) {
        throw std::runtime_error("Router SSH command failed: " + result.output);
    }
    return result.output;
}

std::string RouterController::buildPlinkCommand(const std::string& remoteCommand) const {
    const std::string plink = findPlink(options_.plinkPath);
#ifdef _WIN32
    std::ostringstream command;
    command << quoteOnlyWhenNeeded(plink)
            << " -ssh -batch -no-antispoof";
    if (!options_.hostKey.empty()) {
        command << " -hostkey " << shellQuote(options_.hostKey);
    }
    command << " -pw " << shellQuote(options_.password)
            << " " << shellQuote(options_.user + "@" + options_.host)
            << " " << shellQuote(remoteCommand);
    return command.str();
#else
    std::ostringstream command;
    command << shellQuote(plink)
            << " -o BatchMode=yes "
            << shellQuote(options_.user + "@" + options_.host)
            << " " << shellQuote(remoteCommand);
    return command.str();
#endif
}

} // namespace wifi
