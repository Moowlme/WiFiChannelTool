#pragma once

#include "WiFiTool/Models.h"

#include <memory>

namespace wifi {

// 平台扫描器统一接口。Windows/Linux 采集细节完全隐藏在实现文件中。
class IScanner {
public:
    virtual ~IScanner() = default;
    virtual ScanResult scan() const = 0;
};

// 根据当前编译平台创建对应扫描器。非 Windows/Linux 平台返回 nullptr。
std::unique_ptr<IScanner> createPlatformScanner();
// 构造固定样例，便于无无线网卡/无权限环境下验证算法和输出格式。
ScanResult makeSampleScan();

} // namespace wifi
