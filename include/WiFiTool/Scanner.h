#pragma once

#include "WiFiTool/Models.h"

#include <memory>

namespace wifi {

// 平台扫描器统一接口。
// Windows 实现使用 Native WLAN API；Linux 实现优先调用 nmcli/iw。
class IScanner {
public:
    virtual ~IScanner() = default;

    // 发起一次扫描并返回 BSSID 级结果。实现应尽量刷新无线缓存，但不保证所有驱动
    // 都能同步返回最新 Beacon/Probe Response。
    virtual ScanResult scan() const = 0;
};

// 根据当前编译平台创建扫描器。非 Windows/Linux 平台返回 nullptr。
std::unique_ptr<IScanner> createPlatformScanner();

// 固定样例数据，用于无无线网卡、无权限环境下验证算法、CLI 输出和 GUI 展示。
ScanResult makeSampleScan();

} // namespace wifi
