# WiFiChannelTool 技术细节

本文档说明 WiFiChannelTool 的项目结构、跨平台采集方式、5 GHz / 80 MHz 信道建模、评分算法和已知限制。

## 目标

WiFiChannelTool 是一个 Windows / Linux 跨平台的文本模式 Wi-Fi 信道分析工具，主要面向 5 GHz、80 MHz 带宽场景。

工具运行后会：

1. 扫描当前环境中的 Wi-Fi 网络。
2. 提取 SSID、BSSID、信道、频率、信号强度、带宽、安全类型等信息。
3. 根据 5 GHz 80 MHz 信道块进行重叠分析。
4. 综合信号强度、重叠数量、带宽、DFS、国别码等因素评分。
5. 输出候选信道排名，并推荐最合适的 80 MHz 信道块。

## 项目结构

```text
WiFiChannelTool/
  CMakeLists.txt
  README.md
  TECHNICAL_DETAILS.md
  include/WiFiTool/
    Analyzer.h
    CommandRunner.h
    JsonLite.h
    Models.h
    Scanner.h
  src/
    Analyzer.cpp
    CommandRunner.cpp
    JsonLite.cpp
    LinuxScanner.cpp
    main.cpp
    ScannerFactory.cpp
    WindowsScanner.cpp
  tests/
    AnalyzerTests.cpp
  sample/
    scan.json
```

核心模块说明：

| 模块 | 作用 |
| --- | --- |
| `Models.h` | 定义网络、扫描结果、信道块、评分结果等数据结构 |
| `Scanner.h` | 定义跨平台扫描接口 `IScanner` |
| `WindowsScanner.cpp` | Windows 下通过 Native WLAN API 采集 Wi-Fi BSS 信息 |
| `LinuxScanner.cpp` | Linux 下通过 `nmcli` 和 `iw reg get` 采集 Wi-Fi 信息 |
| `Analyzer.cpp` | 实现 5 GHz / 80 MHz 信道建模、干扰评估和推荐算法 |
| `CommandRunner.cpp` | 封装跨平台命令执行，并捕获 stdout / stderr |
| `JsonLite.cpp` | 支持通过 JSON 文件输入离线扫描数据 |
| `main.cpp` | 命令行入口、输出报告、Windows 结束等待逻辑 |

## 构建方式

项目使用 CMake，要求 C++17。

Windows MSVC 构建示例：

```powershell
cmake -S . -B build-msvc-nmake -G "NMake Makefiles"
cmake --build build-msvc-nmake
ctest --test-dir build-msvc-nmake --output-on-failure
```

如果普通 PowerShell 没加载 MSVC 环境，需要先进入 Visual Studio Developer Command Prompt，或手动调用：

```powershell
cmd.exe /c "call ""C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"" x64 && cmake -S . -B build-msvc-nmake -G ""NMake Makefiles"" && cmake --build build-msvc-nmake"
```

Linux 构建示例：

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## 运行方式

真实扫描：

```powershell
.\build-msvc-nmake\wifi-channel-tool.exe
```

使用内置样例：

```powershell
.\build-msvc-nmake\wifi-channel-tool.exe --sample
```

使用 JSON 文件：

```powershell
.\build-msvc-nmake\wifi-channel-tool.exe --input sample\scan.json
```

手动指定国别码：

```powershell
.\build-msvc-nmake\wifi-channel-tool.exe --country CN
```

Windows 常常无法从 `netsh` 暴露 regulatory domain，因此真实使用时建议用 `--country CN`、`--country US` 等参数明确覆盖。

跳过 Windows 结束等待：

```powershell
.\build-msvc-nmake\wifi-channel-tool.exe --sample --no-pause
```

默认情况下，Windows 运行结束后会等待按键，或 10 秒后自动关闭，方便双击查看输出。

## 数据模型

### Network

`Network` 表示扫描到的一个 Wi-Fi BSSID。

关键字段：

| 字段 | 说明 |
| --- | --- |
| `ssid` | 网络名称 |
| `bssid` | AP 的 MAC 地址 |
| `channel` | 主信道 |
| `frequencyMHz` | 频率，单位 MHz |
| `signalDbm` | 信号强度，单位 dBm |
| `widthMHz` | 估计信道宽度，例如 20 / 40 / 80 / 160 |
| `security` | 安全类型，例如 WPA2 / WPA3 |

### ScanResult

`ScanResult` 表示一次扫描结果。

关键字段：

| 字段 | 说明 |
| --- | --- |
| `countryCode` | 国别码，例如 `US`、`CN`、`JP`、`UNKNOWN` |
| `currentChannel` | 当前连接信道，无法获取时为 0 |
| `requestedBandwidthMHz` | 期望带宽，目前按 80 MHz 分析 |
| `networks` | 扫描到的 Wi-Fi 网络列表 |
| `warnings` | 采集过程中的限制或错误说明 |

### ChannelBlock

`ChannelBlock` 表示一个候选 80 MHz 信道块。

例如：

| Primary | Center | 说明 |
| --- | --- | --- |
| 36 | 42 | UNII-1 非 DFS |
| 52 | 58 | UNII-2A DFS |
| 100 | 106 | UNII-2C DFS |
| 116 | 122 | UNII-2C DFS |
| 132 | 138 | UNII-2C DFS |
| 149 | 155 | UNII-3 非 DFS |

工具以 80 MHz 中心信道进行重叠分析，因为对于干扰判断来说，整个 80 MHz 频段范围比单个 primary channel 更重要。

## 频段与信道换算

5 GHz 信道频率换算：

```text
frequencyMHz = 5000 + channel * 5
```

示例：

| 信道 | 频率 |
| --- | --- |
| 36 | 5180 MHz |
| 52 | 5260 MHz |
| 100 | 5500 MHz |
| 149 | 5745 MHz |

2.4 GHz 信道换算：

```text
frequencyMHz = 2407 + channel * 5
```

信道 14 特殊处理为 2484 MHz。

## Windows 采集实现

Windows 使用：

```powershell
WlanScan
WlanQueryInterface
WlanGetNetworkBssList
WlanGetAvailableNetworkList
```

采集逻辑：

1. 通过 Windows Native WLAN API 的 `WlanOpenHandle` / `WlanEnumInterfaces` / `WlanScan` 主动请求无线网卡刷新扫描。
2. `WlanScan` 是异步请求，因此程序等待约 3 秒，让驱动有时间更新 BSS 缓存。
3. 通过 `WlanQueryInterface` 读取当前连接 SSID / BSSID。
4. 通过 `WlanGetNetworkBssList` 读取刷新后的 BSS 列表。
5. SSID、BSSID、RSSI、中心频率直接来自 Windows WLAN API 结构体。
6. 通过 `WlanGetAvailableNetworkList` 辅助补充安全类型。

这样做的目的是避免直接读取系统上一轮缓存结果，同时避开 `netsh` 文本输出的本地化和编码问题。

### Windows 带宽判断

Windows WLAN API 不直接给出一个“实际占用带宽 MHz”的简单字段，因此工具会解析 beacon / probe response 中的 Information Elements。

判断顺序：

1. 优先解析 VHT Operation IE，Element ID 为 `192`。
   - channel width 为 `0` 时表示 20 / 40 MHz，继续参考 HT Operation。
   - channel width 为 `1` 时通常表示 80 MHz；如果存在第二中心频段，则按 160 / 80+80 MHz 处理。
   - channel width 为 `2` 或 `3` 时按 160 MHz 处理。
2. 如果没有 VHT Operation，则解析 HT Operation IE，Element ID 为 `61`。
   - secondary channel offset 为 0 时按 20 MHz。
   - secondary channel offset 为 above / below 时按 40 MHz。
3. 如果 IE 不存在或不可解析，最后才根据 PHY 类型保守推断。
   - 2.4 GHz 默认 20 MHz。
   - 5 GHz / 6 GHz 的 802.11ac / ax / be 默认 80 MHz。
   - 802.11n 默认 40 MHz。

因此当前版本比只看 `802.11ac/ax` 更准确。比如 2.4 GHz 的 802.11n AP 如果 HT Operation 表明启用了 secondary channel，会显示为 40M；5 GHz 的 VHT AP 会根据 VHT Operation 显示 80M 或 160M。

### Windows 权限限制

较新的 Windows 版本可能要求开启位置权限，否则 `netsh wlan` 会返回类似：

```text
Network shell commands need location permission to access WLAN information.
```

这不是程序错误，而是系统隐私权限限制。需要在 Windows 设置中打开 Location services。

## Linux 采集实现

Linux 使用：

```bash
nmcli -t -f SSID,BSSID,CHAN,FREQ,SIGNAL,RATE,SECURITY dev wifi list --rescan yes
iw reg get
```

采集逻辑：

1. `nmcli --rescan yes` 请求 NetworkManager 刷新扫描并获取 Wi-Fi 列表。
2. `iw reg get` 获取 regulatory domain / country code。
3. `SIGNAL` 百分比同样粗略转换为 dBm。
4. `RATE` 字段中如果包含 80 / 160 等信息，则用来估计带宽。

Linux 下如果没有 NetworkManager 或无线设备不可用，工具会输出 warning。

## 80 MHz 信道块建模

工具内置以下 5 GHz / 80 MHz 候选块：

| Primary | Center | 频段 | DFS |
| --- | --- | --- | --- |
| 36 | 42 | UNII-1 | 否 |
| 52 | 58 | UNII-2A | 是 |
| 100 | 106 | UNII-2C | 是 |
| 116 | 122 | UNII-2C | 是 |
| 132 | 138 | UNII-2C | 是 |
| 149 | 155 | UNII-3 | 否 |

每个候选块被视为一个频率区间：

```text
blockLowMHz = centerFrequencyMHz - 40
blockHighMHz = centerFrequencyMHz + 40
```

对于扫描到的网络，也按其估计带宽转换成频率区间：

```text
networkLowMHz = networkCenterMHz - widthMHz / 2
networkHighMHz = networkCenterMHz + widthMHz / 2
```

两个区间相交即认为存在频谱重叠：

```text
blockLowMHz < networkHighMHz && networkLowMHz < blockHighMHz
```

这种方式比只比较 primary channel 更准确，尤其适合 40 / 80 / 160 MHz 场景。

## 评分算法

每个候选信道块从基础分开始：

```text
score = 100 - interference
```

### 干扰权重

干扰不是简单按 SSID 数量计算，而是根据重叠网络的信号强度和带宽估算。

信号强度权重：

```cpp
weight = pow(10.0, (clampedDbm + 95) / 20.0)
```

其中 `clampedDbm` 被限制在 `[-95, -25]` 范围内。

含义：

| 信号 | 影响 |
| --- | --- |
| 很强，例如 -35 dBm | 强干扰，显著扣分 |
| 中等，例如 -65 dBm | 中等扣分 |
| 很弱，例如 -90 dBm | 影响较小 |

带宽权重：

```cpp
widthWeight = sqrt(widthMHz / 20.0)
```

例如：

| 带宽 | 权重趋势 |
| --- | --- |
| 20 MHz | 基础影响 |
| 40 MHz | 更大影响 |
| 80 MHz | 明显更大影响 |
| 160 MHz | 最大影响 |

最终干扰：

```text
interference += signalWeight * widthWeight
```

### DFS 调整

DFS 信道不是不能用，但存在雷达检测、等待 CAC、被迫换信道、部分设备兼容性差等问题。

当前规则：

```text
DFS 信道: score -= 8
非 DFS 信道: score += 5
```

这意味着：

- 如果 DFS 信道明显更干净，仍可能被推荐。
- 如果非 DFS 和 DFS 差距不大，优先推荐非 DFS。

### 当前信道微调

如果候选 primary channel 接近当前信道，会给予小幅加分：

```text
abs(candidatePrimary - currentChannel) <= 6 时 score += 2
```

这个设计表示切换成本可能略低，但它不会压过强干扰因素。

## 国别码处理

不同国家 / 地区允许的 5 GHz 信道不同，工具目前实现了保守规则。

示例：

| 国别码 | 处理 |
| --- | --- |
| `US` | 默认候选块可用 |
| `CN` | 允许 UNII-1、UNII-2A、UNII-3 的常见 80 MHz 块，限制 5470 - 5725 MHz 对应块 |
| `JP` | 保守限制部分高频块 |
| `UNKNOWN` | 不强行禁用，但输出 warning，优先非 DFS |

注意：真实法规会受设备认证、驱动、AP 模式、室内外、发射功率、DFS 支持等影响。当前实现以“安全保守推荐”为目标，不替代专业频谱规划。

## 输出内容

程序输出包含：

1. 检测到的国家 / 地区。
2. 请求带宽。
3. 当前信道。
4. 附近网络列表。
5. 80 MHz 候选块排名。
6. 最终推荐。
7. warning 信息。

示例：

```text
80 MHz candidate ranking
  Primary   Center    DFS       Score       Overlap     Note
  52        58        yes       92.0        0           UNII-2A DFS
  116       122       yes       92.0        0           UNII-2C DFS
  36        42        no        34.8        2           UNII-1

Recommendation
  Use primary channel 52 with 80 MHz center channel 58 (5290 MHz).
```

## JSON 离线输入

可以通过 `--input` 使用离线数据，便于测试和复现。

格式：

```json
{
  "country": "US",
  "currentChannel": 149,
  "requestedBandwidthMHz": 80,
  "networks": [
    {
      "ssid": "Home-5G",
      "bssid": "00:11:22:33:44:55",
      "channel": 149,
      "frequencyMHz": 5745,
      "signalDbm": -43,
      "widthMHz": 80,
      "security": "WPA2"
    }
  ]
}
```

运行：

```powershell
.\build-msvc-nmake\wifi-channel-tool.exe --input sample\scan.json
```

## 测试

当前测试位于：

```text
tests/AnalyzerTests.cpp
```

覆盖内容：

1. 5 GHz 信道与频率换算。
2. 频段识别。
3. 样例扫描数据能得到有效推荐。
4. 强干扰信道不会被错误推荐。

运行：

```powershell
ctest --test-dir build-msvc-nmake --output-on-failure
```

## 已知限制

1. Windows WLAN API 不暴露 regulatory country code，需要 `--country` 手动指定更可靠。
2. Windows 带宽来自 HT/VHT Operation IE 解析；如果 AP 不广播相关 IE，则会退回 PHY 类型推断。
3. 6 GHz HE / EHT Operation 的完整带宽解析尚未实现。
4. 当前未实现 6 GHz Wi-Fi 6E / Wi-Fi 7 信道推荐。
5. 当前未考虑 AP 发射功率、噪声底、SNR、信道利用率、非 Wi-Fi 干扰源。
6. DFS 规则是通用保守模型，未精确到每个国家的完整法规表。
7. 80 MHz 内 secondary channel 的具体摆放在部分平台上不可见，因此重叠判断偏保守。

## 后续可扩展方向

建议后续增强：

1. Windows 增加 HE / EHT Operation IE 的完整解析，提升 6 GHz / Wi-Fi 7 判断能力。
2. Linux 增加 `iw dev wlan0 scan` 解析，获取更完整的 HT / VHT / HE 能力。
3. 引入完整 regulatory database，按国家精确过滤可用信道。
4. 增加 20 / 40 / 160 MHz 模式。
5. 增加 6 GHz 支持。
6. 增加 CSV / Markdown / JSON 报告导出。
7. 增加简单 GUI 或 Web UI。
8. 支持定时扫描，观察信道环境变化趋势。

## 推荐结果解释原则

工具推荐的是“在当前扫描数据下，预计干扰较小且兼容性较好的 80 MHz 信道块”。

当前连接的 AP 也会参与干扰评分。这个工具默认服务于“新设备 / 新 AP 应该选择哪个信道”的决策场景，因此已有自家 Wi-Fi 仍然代表真实频谱占用。

实际部署时还应考虑：

1. 路由器所在国家 / 地区设置。
2. 终端设备是否支持 DFS。
3. 是否需要优先低延迟和稳定性。
4. 周围 AP 是否会自动换信道。
5. 当前扫描是否覆盖了高峰时段。

如果追求稳定，通常优先非 DFS 且干扰较低的信道。

如果周围非 DFS 信道非常拥挤，DFS 信道可能获得更高吞吐，但要接受雷达检测导致的换信道风险。

## 路由器自动配置模式

当前版本支持通过本地 `config.ini` 驱动 GL.iNet / OpenWrt 路由器自动配置。程序启动时会按顺序查找：

1. 当前工作目录下的 `config.ini`。
2. exe 所在目录下的 `config.ini`。

配置示例：

```ini
[router]
router_ip=192.168.8.1
router_user=root
router_password=your-router-admin-password
router_hostkey=SHA256:your-plink-host-key
plink_path=tools\plink.exe
auto_apply=true
```

当存在配置文件且没有指定 `--sample` / `--input` 等离线模式时，双击 exe 会执行以下流程：

1. 通过 Plink/SSH 连接路由器。
2. 执行 `uci -q show wireless`，解析 `wifi-device` 和 `wifi-iface`。
3. 找到 5 GHz radio，读取当前 `channel`、`country`、`htmode`。
4. 读取该 5 GHz radio 管理的 BSSID，用于后续排除路由器自身信号。
5. 调用平台扫描器刷新并扫描附近 Wi-Fi。
6. 如果命令行没有指定 `--country`，评分国别码使用路由器当前 `country`。
7. 评分前从扫描结果里剔除路由器自己的 5 GHz BSSID。
8. 按评分推荐结果写入：
   - `wireless.<radio>.country`
   - `wireless.<radio>.channel`
   - `wireless.<radio>.htmode`
9. 执行 `uci commit wireless; wifi reload`。

如果路由器当前 channel/country/htmode 已经与目标一致，程序会跳过写入和 Wi-Fi reload，避免不必要的无线重启。

### 为什么自动模式要排除自身 BSSID

普通分析模式面向“给新 AP / 新设备选择信道”，所以当前环境里已有的自家 AP 也应该算作真实占用。

路由器自动配置模式不同：目标就是移动这台路由器本身。如果把它当前正在广播的 BSSID 也当成邻居干扰，就会出现“因为自己占着当前信道，所以总想切走”的振荡。因此自动模式会：

- 在路由器状态区展示真实 5 GHz channel / country / htmode。
- 在附近网络展示和评分中排除这台路由器自己的 5 GHz BSSID。
- 评分上下文中把“当前信道”改为路由器当前 5 GHz 信道，而不是电脑当前连接的 Wi-Fi 信道。

Windows 的 Native WLAN API 已经调用 `WlanScan` 主动刷新，但驱动仍可能短时间保留旧 BSS 缓存。对于被管理路由器自身，SSH 读取到的路由器状态比 Windows BSS 缓存更权威。
