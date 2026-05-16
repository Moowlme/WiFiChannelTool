#pragma once

#include "WiFiTool/Models.h"

#include <string>

namespace wifi {

// 解析离线扫描样例。它不是通用 JSON 库，只支持 README 中约定的 scan.json 形状。
ScanResult parseScanJson(const std::string& text);

// 读取文本文件，供 --input 使用。失败时抛出 std::runtime_error。
std::string loadTextFile(const std::string& path);

} // namespace wifi
