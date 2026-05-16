# WiFiChannelTool 后端接口说明

本文面向希望复用后端能力的调用方。核心代码位于 `include/WiFiTool` 和 `src`，UI、CLI 都通过同一套接口工作。

## 推荐调用方式

优先使用 `wifi::AppController`。它已经封装了完整流程：

1. 读取路由器状态，可选。
2. 扫描附近 Wi-Fi，或读取样例/JSON 输入。
3. 应用国别码优先级。
4. 排除受控路由器自身 BSSID，可选。
5. 调用评分器生成候选信道排序。
6. 将推荐信道写回 OpenWrt/GL.iNet 路由器，可选。

```cpp
#include "WiFiTool/AppController.h"

wifi::AppRunOptions options;
options.readRouter = true;
options.applyRouter = false;
options.countryOverride = "CN";
options.router.host = "192.168.8.1";
options.router.user = "root";
options.router.password = "your-password";
options.router.plinkPath = "tools/plink.exe";

options.scoringWeights.interference = 1.0;
options.scoringWeights.density = 1.0;
options.scoringWeights.strongSignal = 1.0;
options.scoringWeights.dfs = 1.0;
options.scoringWeights.regulatory = 1.0;
options.scoringWeights.stability = 1.0;

wifi::AppController controller;
wifi::AppRunResult result = controller.run(options);

if (!result.analysis.scores.empty()) {
    const auto& rec = result.analysis.recommendation;
    // rec.block.primaryChannel 就是建议写入路由器后台的主信道。
}
```

## 国别码优先级

后端统一使用以下优先级：

```text
AppRunOptions.countryOverride
> 路由器读取到的 country
> 扫描器读取到的 countryCode
> CN
```

因此 Windows 无法读取 regulatory domain 时，会默认按中国 `CN` 评分。

## 评分权重

`wifi::ScoringWeights` 的默认值全部为 `1.0`。权重大于 `1.0` 表示放大影响，小于 `1.0` 表示减弱影响。

| 字段 | 默认 | 含义 |
| --- | ---: | --- |
| `interference` | `1.0` | RSSI、带宽、重叠比例带来的干扰扣分 |
| `density` | `1.0` | 重叠 BSSID 数量带来的密度扣分 |
| `strongSignal` | `1.0` | 很强的近距离 AP 额外扣分 |
| `dfs` | `1.0` | DFS 信道风险扣分 |
| `regulatory` | `1.0` | 国别码未知或法规限制扣分 |
| `stability` | `1.0` | 非 DFS、当前信道等稳定性偏好加分 |

## 主要数据结构

### `wifi::ScanResult`

表示一次扫描。`networks` 是 BSSID 级列表，不按 SSID 合并。调用方如果自己提供扫描结果，应尽量填充：

- `ssid`
- `bssid`
- `channel` 或 `frequencyMHz`
- `signalDbm`
- `widthMHz`
- `security`

### `wifi::AnalysisResult`

`scores` 是所有候选 80 MHz 信道块的排序结果。`recommendation` 是第一名。每个 `ChannelScore` 包含总分和各项扣分明细，适合 UI 展示。

### `wifi::RouterStatus`

表示路由器无线配置快照。`managedFiveGHzBssids` 是受控路由器自己的 5 GHz BSSID，给当前路由器换信道时应该排除，避免把自己当成外部干扰。

## 低层接口

如果调用方不需要完整编排，可以直接使用低层接口：

- `wifi::createPlatformScanner()`：创建 Windows/Linux 平台扫描器。
- `wifi::Analyzer::analyze()`：只做评分，不读取系统或路由器。
- `wifi::RouterController::readStatus()`：只读取 OpenWrt/GL.iNet 路由器状态。
- `wifi::RouterController::applyRecommendation()`：只把推荐信道写回路由器。

## 错误处理约定

- 致命错误通过 `std::runtime_error` 抛出，例如路由器密码缺失、SSH 命令失败。
- 非致命问题写入 `warnings`，例如 Windows 无法读取国别码、扫描器降级。
- `RouterController::applyRecommendation()` 返回 `false` 表示配置已经匹配推荐值，因此跳过重载，不代表失败。

## 敏感信息

`config.ini` 会保存路由器密码，已经被 `.gitignore` 忽略。代码和日志不输出 Wi-Fi 密码。对外分发时请确认 `config.ini` 是否应该随安装包一起提供。
