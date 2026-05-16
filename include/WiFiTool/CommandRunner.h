#pragma once

#include <string>

namespace wifi {

// 外部命令执行结果。Linux 扫描依赖 nmcli/iw，Windows 路由器控制可能依赖 plink。
struct CommandResult {
    int exitCode = -1;
    std::string output;
};

// 执行命令并合并 stdout/stderr。失败不会抛异常，而是通过 exitCode 和 output 交给调用方解释。
CommandResult runCommand(const std::string& command);

} // namespace wifi
