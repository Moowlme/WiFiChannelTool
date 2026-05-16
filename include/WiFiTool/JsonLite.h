#pragma once

#include "WiFiTool/Models.h"

#include <string>

namespace wifi {

// 解析离线扫描样例。这里不是通用 JSON 库，只支持 README 中约定的 scan.json 形状。
ScanResult parseScanJson(const std::string& text);
// 读取文本文件，供 --input 使用。
std::string loadTextFile(const std::string& path);

} // namespace wifi
