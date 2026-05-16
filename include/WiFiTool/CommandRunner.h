#pragma once

#include <string>

namespace wifi {

// 外部命令执行结果。Linux 采集仍依赖 nmcli/iw，因此保留一个轻量封装。
struct CommandResult {
    int exitCode = -1;
    std::string output;
};

// 执行命令并合并 stdout/stderr，方便把系统错误信息放进 warning。
CommandResult runCommand(const std::string& command);

} // namespace wifi
