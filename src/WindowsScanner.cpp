#include "WiFiTool/Scanner.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <wlanapi.h>
#endif

namespace wifi {
namespace {

#ifdef _WIN32

std::string windowsError(DWORD code) {
    // 这里保留错误码而不是做 FormatMessage，是为了避免本地化字符串带来的编码问题。
    return "Windows error " + std::to_string(static_cast<unsigned long>(code));
}

std::string ssidToString(const DOT11_SSID& ssid) {
    // DOT11_SSID 不是以 0 结尾的 C 字符串，必须按 uSSIDLength 构造。
    return std::string(
        reinterpret_cast<const char*>(ssid.ucSSID),
        reinterpret_cast<const char*>(ssid.ucSSID) + ssid.uSSIDLength);
}

std::string bssidToString(const DOT11_MAC_ADDRESS& bssid) {
    // BSSID 是 6 字节 MAC 地址，统一格式化成小写 xx:xx:xx:xx:xx:xx。
    char buffer[18] = {};
    std::snprintf(buffer, sizeof(buffer), "%02x:%02x:%02x:%02x:%02x:%02x",
        bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
    return buffer;
}

std::string securityName(const WLAN_AVAILABLE_NETWORK& network) {
    // WlanGetNetworkBssList 的 BSS entry 不直接给“人类可读”的安全类型，
    // 因此用 WlanGetAvailableNetworkList 的 SSID 级信息补充。
    if (!network.bSecurityEnabled) {
        return "Open";
    }

    switch (network.dot11DefaultAuthAlgorithm) {
    case DOT11_AUTH_ALGO_WPA: return "WPA-Enterprise";
    case DOT11_AUTH_ALGO_WPA_PSK: return "WPA-Personal";
    case DOT11_AUTH_ALGO_RSNA: return "WPA2-Enterprise";
    case DOT11_AUTH_ALGO_RSNA_PSK: return "WPA2-Personal";
    case DOT11_AUTH_ALGO_80211_SHARED_KEY: return "WEP";
    default: return "Secured";
    }
}

int frequencyKHzToMHz(ULONG frequencyKHz) {
    // WLAN_BSS_ENTRY.ulChCenterFrequency 单位是 kHz，分析器内部统一用 MHz。
    return static_cast<int>((frequencyKHz + 500) / 1000);
}

// 带宽估计结果。fromInformationElement 用于区分“真实解析到 IE”和“最后兜底猜测”。
// 当前输出只展示 widthMHz，后续如果要展示置信度可以直接用这个字段扩展。
struct WidthEstimate {
    int widthMHz = 20;
    bool fromInformationElement = false;
};

int inferWidthMHz(int channel, DOT11_PHY_TYPE phyType) {
    // 兜底路径：只有在 beacon/probe response 没有 HT/VHT Operation IE 时使用。
    // 它比 IE 解析粗糙，但比全部按 20 MHz 更适合 5 GHz 规划。
    const int frequency = channelToFrequencyMHz(channel);
    const Band band = bandFromFrequency(frequency);
    if (band == Band::GHz2_4) {
        return 20;
    }

    const int phy = static_cast<int>(phyType);
    if (band == Band::GHz5 || band == Band::GHz6) {
        if (phy >= 8) {
            return 80;
        }
        if (phy == 7) {
            return 40;
        }
    }
    return 20;
}

WidthEstimate estimateWidthFromInformationElements(const WLAN_BSS_ENTRY& entry, int fallbackWidthMHz) {
    // Windows WLAN API 把 beacon/probe response 的 Information Elements 原样挂在
    // WLAN_BSS_ENTRY 后面，通过 ulIeOffset/ulIeSize 定位。
    // 解析这些 IE 可以比单看 802.11ac/ax PHY 类型更准确地判断 20/40/80/160 MHz。
    WidthEstimate estimate;
    estimate.widthMHz = fallbackWidthMHz;

    if (entry.ulIeSize == 0) {
        return estimate;
    }

    const auto* base = reinterpret_cast<const std::uint8_t*>(&entry);
    const auto* ies = base + entry.ulIeOffset;
    const std::size_t size = entry.ulIeSize;

    int htWidthMHz = 0;
    int vhtWidthMHz = 0;

    std::size_t offset = 0;
    while (offset + 2 <= size) {
        // 每个 IE 的格式都是：Element ID 1 字节 + Length 1 字节 + Payload。
        const std::uint8_t elementId = ies[offset];
        const std::uint8_t length = ies[offset + 1];
        offset += 2;
        if (offset + length > size) {
            break;
        }

        const std::uint8_t* data = ies + offset;
        if (elementId == 61 && length >= 2) {
            // HT Operation IE:
            // data[1] 低两位表示 secondary channel offset。
            // 0 表示没有 secondary channel，即 20 MHz；
            // 1/3 表示 secondary channel 在上方/下方，即 40 MHz。
            const std::uint8_t secondaryChannelOffset = data[1] & 0x03;
            htWidthMHz = (secondaryChannelOffset == 1 || secondaryChannelOffset == 3) ? 40 : 20;
        } else if (elementId == 192 && length >= 3) {
            // VHT Operation IE:
            // channel width 0 表示仍由 HT 决定 20/40；
            // 1 通常是 80 MHz，如果 center segment 1 存在则可能是 160/80+80；
            // 2/3 按 160 MHz 级别处理，评分层统一归一化到 160。
            const std::uint8_t channelWidth = data[0];
            const std::uint8_t centerSegment0 = data[1];
            const std::uint8_t centerSegment1 = data[2];
            if (channelWidth == 0) {
                vhtWidthMHz = htWidthMHz != 0 ? htWidthMHz : 20;
            } else if (channelWidth == 1) {
                vhtWidthMHz = centerSegment1 == 0 ? 80 : 160;
                if (centerSegment1 != 0 && std::abs(static_cast<int>(centerSegment1) - static_cast<int>(centerSegment0)) == 8) {
                    vhtWidthMHz = 160;
                }
            } else if (channelWidth == 2 || channelWidth == 3) {
                vhtWidthMHz = 160;
            }
        }

        offset += length;
    }

    if (vhtWidthMHz != 0) {
        // VHT 信息优先级高于 HT，因为 802.11ac/ax 5 GHz 宽信道主要由 VHT/后续能力描述。
        estimate.widthMHz = vhtWidthMHz;
        estimate.fromInformationElement = true;
        return estimate;
    }
    if (htWidthMHz != 0) {
        // 没有 VHT 时，用 HT Operation 至少可以准确区分 20/40 MHz。
        estimate.widthMHz = htWidthMHz;
        estimate.fromInformationElement = true;
        return estimate;
    }

    return estimate;
}

void requestFreshScan(HANDLE client, const WLAN_INTERFACE_INFO_LIST& interfaces, std::vector<std::string>& warnings) {
    // WlanScan 只是发起刷新请求，不会同步返回新的 BSS 列表。
    // 因此请求成功后需要短暂等待，让驱动更新缓存。
    bool requestedAnyScan = false;
    for (DWORD i = 0; i < interfaces.dwNumberOfItems; ++i) {
        const auto& info = interfaces.InterfaceInfo[i];
        const DWORD result = WlanScan(client, &info.InterfaceGuid, nullptr, nullptr, nullptr);
        if (result == ERROR_SUCCESS) {
            requestedAnyScan = true;
        } else {
            warnings.push_back("Unable to refresh one WLAN interface before reading networks: " + windowsError(result) + ".");
        }
    }

    if (interfaces.dwNumberOfItems == 0) {
        warnings.push_back("No WLAN interface was found for a fresh scan.");
    }

    if (requestedAnyScan) {
        // WlanScan is asynchronous. A short wait lets the driver update the BSS
        // cache while still keeping double-click usage reasonably quick.
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
}

std::map<std::string, std::string> readSecurityBySsid(HANDLE client, const GUID& interfaceGuid) {
    // 可用网络列表是 SSID 级别，而 BSS 列表是 BSSID 级别。
    // 安全类型通常同一 SSID 下保持一致，所以这里用 SSID 做一个辅助映射。
    std::map<std::string, std::string> securityBySsid;
    PWLAN_AVAILABLE_NETWORK_LIST networks = nullptr;
    const DWORD result = WlanGetAvailableNetworkList(client, &interfaceGuid, 0, nullptr, &networks);
    if (result != ERROR_SUCCESS || networks == nullptr) {
        return securityBySsid;
    }

    for (DWORD i = 0; i < networks->dwNumberOfItems; ++i) {
        const auto& network = networks->Network[i];
        securityBySsid[ssidToString(network.dot11Ssid)] = securityName(network);
    }

    WlanFreeMemory(networks);
    return securityBySsid;
}

void readCurrentConnection(HANDLE client, const GUID& interfaceGuid, ScanResult& scan) {
    // 当前连接信息不是必须项，但能帮助用户确认“当前信道”和当前连接 AP。
    DWORD dataSize = 0;
    WLAN_OPCODE_VALUE_TYPE opcodeType = wlan_opcode_value_type_invalid;
    PWLAN_CONNECTION_ATTRIBUTES attributes = nullptr;
    const DWORD result = WlanQueryInterface(
        client,
        &interfaceGuid,
        wlan_intf_opcode_current_connection,
        nullptr,
        &dataSize,
        reinterpret_cast<PVOID*>(&attributes),
        &opcodeType);

    if (result != ERROR_SUCCESS || attributes == nullptr) {
        return;
    }

    if (attributes->isState == wlan_interface_state_connected) {
        scan.currentSsid = ssidToString(attributes->wlanAssociationAttributes.dot11Ssid);
        scan.currentBssid = bssidToString(attributes->wlanAssociationAttributes.dot11Bssid);
    }

    WlanFreeMemory(attributes);
}

void readBssList(HANDLE client, const GUID& interfaceGuid, ScanResult& scan) {
    // BSS 列表是 Windows 上最稳定的扫描数据来源：
    // 它直接给出 BSSID、RSSI、中心频率和原始 Information Elements。
    const auto securityBySsid = readSecurityBySsid(client, interfaceGuid);
    PWLAN_BSS_LIST bssList = nullptr;
    const DWORD result = WlanGetNetworkBssList(
        client,
        &interfaceGuid,
        nullptr,
        dot11_BSS_type_any,
        FALSE,
        nullptr,
        &bssList);

    if (result != ERROR_SUCCESS || bssList == nullptr) {
        scan.warnings.push_back("Unable to read Windows WLAN BSS list: " + windowsError(result) + ".");
        return;
    }

    for (DWORD i = 0; i < bssList->dwNumberOfItems; ++i) {
        const auto& entry = bssList->wlanBssEntries[i];
        Network network;
        // 这里以 BSSID 为单位入库。同名 SSID 的多个 AP 不合并，因为它们会分别占用空口。
        network.ssid = ssidToString(entry.dot11Ssid);
        network.bssid = bssidToString(entry.dot11Bssid);
        network.frequencyMHz = frequencyKHzToMHz(entry.ulChCenterFrequency);
        network.channel = frequencyToChannel(network.frequencyMHz);
        network.signalDbm = static_cast<int>(entry.lRssi);
        const int fallbackWidthMHz = inferWidthMHz(network.channel, entry.dot11BssPhyType);
        const auto widthEstimate = estimateWidthFromInformationElements(entry, fallbackWidthMHz);
        network.widthMHz = widthEstimate.widthMHz;
        const auto security = securityBySsid.find(network.ssid);
        network.security = security != securityBySsid.end() ? security->second : "";
        scan.networks.push_back(network);

        if (!scan.currentBssid.empty() && network.bssid == scan.currentBssid) {
            // 当前信道以实际匹配到的 BSSID 为准，避免只依赖 current_connection 的部分字段。
            scan.currentChannel = network.channel;
        }
    }

    WlanFreeMemory(bssList);
}

#endif

class WindowsScanner final : public IScanner {
public:
    ScanResult scan() const override {
        ScanResult scan;
        scan.countryCode = "UNKNOWN";
        scan.warnings.push_back("Windows WLAN API does not expose regulatory country code; channel width is parsed from HT/VHT operation IEs when present, then inferred from PHY type as fallback.");

#ifdef _WIN32
        DWORD negotiatedVersion = 0;
        HANDLE client = nullptr;
        DWORD result = WlanOpenHandle(2, nullptr, &negotiatedVersion, &client);
        if (result != ERROR_SUCCESS) {
            scan.warnings.push_back("Unable to open Windows WLAN handle: " + windowsError(result) + ".");
            return scan;
        }

        PWLAN_INTERFACE_INFO_LIST interfaces = nullptr;
        result = WlanEnumInterfaces(client, nullptr, &interfaces);
        if (result != ERROR_SUCCESS || interfaces == nullptr) {
            scan.warnings.push_back("Unable to enumerate Windows WLAN interfaces: " + windowsError(result) + ".");
            WlanCloseHandle(client, nullptr);
            return scan;
        }

        requestFreshScan(client, *interfaces, scan.warnings);

        for (DWORD i = 0; i < interfaces->dwNumberOfItems; ++i) {
            // 多网卡机器上逐个接口采集；最终结果合并给分析器。
            const auto& info = interfaces->InterfaceInfo[i];
            readCurrentConnection(client, info.InterfaceGuid, scan);
            readBssList(client, info.InterfaceGuid, scan);
        }

        WlanFreeMemory(interfaces);
        WlanCloseHandle(client, nullptr);

        if (scan.networks.empty()) {
            scan.warnings.push_back("No WLAN BSS entries were returned by the Windows WLAN API.");
        }
#endif
        return scan;
    }
};

} // namespace

std::unique_ptr<IScanner> createWindowsScanner() {
    return std::make_unique<WindowsScanner>();
}

} // namespace wifi
