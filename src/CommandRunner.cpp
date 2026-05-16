#include "WiFiTool/CommandRunner.h"

#include <array>
#include <cstdio>
#include <memory>

namespace wifi {

CommandResult runCommand(const std::string& command) {
    CommandResult result;
    // 将 stderr 合并到 stdout，确保 nmcli/iw/netsh 的错误信息也能进入 warning。
    const std::string redirectedCommand = command + " 2>&1";
#ifdef _WIN32
    // _popen/popen 用 unique_ptr 管理，避免早退时泄露管道句柄。
    std::unique_ptr<FILE, decltype(&_pclose)> pipe(_popen(redirectedCommand.c_str(), "r"), _pclose);
#else
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(redirectedCommand.c_str(), "r"), pclose);
#endif
    if (!pipe) {
        result.exitCode = -1;
        return result;
    }

    std::array<char, 512> buffer{};
    while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe.get()) != nullptr) {
        // 按块追加输出；不在这里做编码转换，交给具体平台扫描器解释。
        result.output += buffer.data();
    }

#ifdef _WIN32
    // release 后交给 _pclose/pclose 关闭，并记录命令退出码。
    result.exitCode = _pclose(pipe.release());
#else
    result.exitCode = pclose(pipe.release());
#endif
    return result;
}

} // namespace wifi
