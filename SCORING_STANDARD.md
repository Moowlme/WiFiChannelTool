# WiFiChannelTool 评分标准说明

本文档详细说明 WiFiChannelTool 如何给 5 GHz / 80 MHz 候选信道打分，以及后续还可以继续纳入哪些影响因素。

当前评分目标不是做专业频谱仪替代品，而是在普通 Windows / Linux 终端可获取的数据范围内，给出一个足够稳健、可解释、适合家用或小型办公场景的信道推荐。

## 总体原则

每个 80 MHz 候选信道块从 100 分开始。

然后按照以下因素扣分或加分：

```text
finalScore =
    100
    - interferencePenalty
    - densityPenalty
    - strongSignalPenalty
    + stabilityBonus
    - dfsPenalty
    - regulatoryPenalty
```

最终分数被限制在 0 到 100 之间。

实现上，稳定性加分只用于抵消无线负载扣分，不会抵消 DFS / 国别码这类风险扣分，也不会把无干扰信道顶到 100 分以上。

分数解释：

| 分数区间 | 含义 |
| --- | --- |
| 90 - 100 | 很干净，通常是优先选择 |
| 75 - 89 | 可用，存在少量干扰或风险 |
| 60 - 74 | 一般，可能有可感知竞争 |
| 40 - 59 | 较拥挤，不建议优先选择 |
| 0 - 39 | 干扰或风险明显，除非没有其他选择 |

## 当前候选信道块

工具当前针对 5 GHz / 80 MHz 分析，内置以下候选块：

| Primary | Center | 频率范围近似 | 频段 | DFS |
| --- | --- | --- | --- | --- |
| 36 | 42 | 5170 - 5250 MHz | UNII-1 | 否 |
| 52 | 58 | 5250 - 5330 MHz | UNII-2A | 是 |
| 100 | 106 | 5490 - 5570 MHz | UNII-2C | 是 |
| 116 | 122 | 5570 - 5650 MHz | UNII-2C | 是 |
| 132 | 138 | 5650 - 5730 MHz | UNII-2C | 是 |
| 149 | 155 | 5735 - 5815 MHz | UNII-3 | 否 |

说明：

- `Primary` 是路由器常见配置入口里的主信道。
- `Center` 是 80 MHz 频宽实际用于建模的中心信道。
- 干扰判断以整个 80 MHz 频率区间为准，而不是只看 primary channel。

## 影响因素分析

### 1. 频谱重叠

这是最核心的因素。

对于每个候选 80 MHz 块，工具会把它转换为频率区间：

```text
candidateLowMHz = centerFrequencyMHz - 40
candidateHighMHz = centerFrequencyMHz + 40
```

扫描到的网络也会根据其信道宽度转换成频率区间：

```text
networkLowMHz = networkCenterMHz - networkWidthMHz / 2
networkHighMHz = networkCenterMHz + networkWidthMHz / 2
```

如果两个区间相交，就认为存在重叠：

```text
candidateLowMHz < networkHighMHz && networkLowMHz < candidateHighMHz
```

重叠比例：

```text
overlapRatio = overlapMHz / 80
```

重叠比例越高，扣分越多。

### 2. 邻居 AP 信号强度

同一个信道上，强信号邻居比弱信号邻居更值得避开。

当前按 RSSI / dBm 使用分段扣分：

| RSSI | 基础扣分 |
| --- | --- |
| >= -50 dBm | 45 |
| -60 到 -50 dBm | 30 - 45 |
| -70 到 -60 dBm | 15 - 30 |
| -80 到 -70 dBm | 6 - 15 |
| -90 到 -80 dBm | 2 - 6 |
| < -90 dBm | 1 |

设计原因：

- -50 dBm 以上通常代表非常近的 AP，强烈竞争空口时间。
- -60 到 -70 dBm 仍然可能造成明显竞争。
- -80 dBm 以下多数情况下影响有限，但不完全忽略。

Windows `netsh` 通常只提供百分比 Signal，所以工具会粗略转换：

```text
dbm = signalPercent / 2 - 100
```

这是估算值，不等同于专业驱动或频谱仪给出的 RSSI。

### 3. 邻居 AP 带宽

一个 80 MHz 邻居比 20 MHz 邻居占用更多频谱，也更容易造成竞争。

当前带宽权重：

```text
widthWeight = sqrt(networkWidthMHz / 80)
```

典型值：

| 邻居带宽 | 权重 |
| --- | --- |
| 20 MHz | 0.50 |
| 40 MHz | 0.71 |
| 80 MHz | 1.00 |
| 160 MHz | 1.41 |

单个重叠网络的干扰扣分：

```text
networkPenalty = rssiPenalty * widthWeight * overlapRatio
```

### 4. AP 密度

即使每个 AP 信号都不强，大量 AP 也会增加竞争概率。

当前密度扣分：

```text
densityPenalty =
    min(18, overlappingNetworks * 1.5 + max(0, overlappingNetworks - 3) * 2.0)
```

含义：

- 前几个 AP 只做轻微扣分。
- 超过 3 个重叠 AP 后，额外 AP 的影响加重。
- 最大扣分限制为 18，避免“数量”压过“强信号”。

### 5. 强信号邻居额外惩罚

某些场景里，一个特别近的邻居 AP 比多个弱 AP 更麻烦。

当前额外扣分：

| 最强重叠信号 | 额外处理 |
| --- | --- |
| >= -55 dBm | `10 * overlapRatio` |
| >= -65 dBm | `4 * overlapRatio` |
| < -65 dBm | 不额外扣分 |

这项用于强调“近距离强 AP”对稳定性和吞吐的影响。

### 6. DFS 风险

DFS 信道通常更干净，但存在以下问题：

- 路由器启动或换信道时可能需要 CAC 等待。
- 检测到雷达信号时可能被迫换信道。
- 一些老设备或 IoT 设备对 DFS 支持不好。
- 某些地区的 DFS / TPC / 室内外规则更复杂。

当前扣分：

| 条件 | 扣分 |
| --- | --- |
| DFS 信道，国别码已知 | 8 |
| DFS 信道，国别码未知 | 11 |
| 非 DFS 信道 | 0 |

说明：

- DFS 不是禁止使用，只是增加风险成本。
- 如果 DFS 信道明显更干净，仍然会被推荐。
- 如果 DFS 和非 DFS 分数接近，非 DFS 更优先。

### 7. 国别码与法规不确定性

国别码影响可用信道、发射功率、DFS 规则和室内外限制。

当前处理：

| 国别码 | 处理 |
| --- | --- |
| `US` | 默认候选块可用 |
| `CN` | 允许常见的 36/52/149 这几组 80 MHz 块，限制 100/116/132 这几组 5470 - 5725 MHz 块 |
| `JP` | 保守限制部分高频块 |
| `UNKNOWN` / 空 | 不强行禁用，但所有候选扣 2 分，DFS 额外扣分 |

如果某个候选块被当前保守规则判定为不可用，它不会被推荐。

### 8. 稳定性加分

当前有两类小幅加分。

非 DFS 稳定性加分：

```text
nonDfsBonus = 4
```

当前信道所在块加分：

```text
currentChannelBonus = 2
```

设计原因：

- 非 DFS 通常兼容性和稳定性更好。
- 如果当前信道就在候选块内，切换成本可能更低。
- 加分幅度较小，不能压过明显干扰。

## 当前输出字段

候选表中的字段：

| 字段 | 说明 |
| --- | --- |
| `Primary` | 建议配置的主信道 |
| `Center` | 80 MHz 中心信道 |
| `DFS` | 是否为 DFS 信道 |
| `Score` | 最终推荐分，0 - 100 |
| `Overlap` | 与候选块重叠的 5 GHz 网络数量 |
| `Load` | 环境负载扣分，等于 `interferencePenalty + densityPenalty + strongSignalPenalty` |
| `Risk` | 风险扣分，等于 `dfsPenalty + regulatoryPenalty` |
| `Note` | UNII 频段说明 |

推荐详情中会输出评分拆解，例如：

```text
Score = 100 - interference 0.0 - density 0.0 - strong-signal 0.0 - DFS/regulatory 8.0 + stability 0.0.
```

## 评分示例

假设候选块 149 / center 155 上有一个非常强的 80 MHz 邻居：

```text
RSSI = -43 dBm
width = 80 MHz
overlapRatio = 1.0
```

大致影响：

```text
interferencePenalty = 45 * 1.0 * 1.0 = 45
strongSignalPenalty = 10
densityPenalty = 1.5
nonDfsBonus = 4
finalScore = 100 - 45 - 10 - 1.5 + 4 = 47.5
```

如果另一个 DFS 信道完全没有重叠：

```text
finalScore = 100 - dfsPenalty(8) = 92
```

因此工具会推荐更干净的 DFS 信道，同时在原因中提示 DFS 风险。

## 已纳入评分的因素

当前已经纳入：

1. 5 GHz / 80 MHz 频谱重叠。
2. 邻居 AP 信号强度。
3. 邻居 AP 估计带宽。
4. 重叠 AP 数量密度。
5. 强信号邻居额外风险。
6. DFS 风险。
7. 国别码未知风险。
8. 部分国家 / 地区的保守信道限制。
9. 非 DFS 稳定性。
10. 当前信道切换成本。

注意：工具会把当前连接的 AP 也计入负载评分。原因是本工具的主要目标是为新设备或新 AP 选择更合适的信道；从新设备视角看，已有自家 Wi-Fi 也会占用空口时间，因此不应被排除。

## 建议后续纳入的因素

以下因素对真实体验也有影响，但当前 Windows `netsh` / Linux `nmcli` 不一定能稳定提供，需要更底层 API 或更复杂解析。

### 1. 信道利用率

信道利用率比 AP 数量更准确。

例如一个 AP 信号很强但几乎空闲，可能比多个正在高负载传输的 AP 更好。

可加入指标：

```text
channelUtilizationPercent
airtimeBusyPercent
```

建议评分：

| 利用率 | 扣分 |
| --- | --- |
| < 20% | 0 - 5 |
| 20% - 50% | 5 - 20 |
| 50% - 80% | 20 - 40 |
| > 80% | 40+ |

### 2. 噪声底与 SNR

单看 RSSI 不够，还要看噪声底。

```text
SNR = signalDbm - noiseFloorDbm
```

噪声底高时，即使邻居 AP 少，链路质量也可能不好。

建议：

| 噪声底 | 影响 |
| --- | --- |
| <= -95 dBm | 很好 |
| -95 到 -90 dBm | 正常 |
| -90 到 -85 dBm | 偏吵 |
| > -85 dBm | 明显扣分 |

### 3. 当前 AP 自身信号

如果能知道当前连接 AP 的 RSSI，推荐应结合“切换后终端是否仍有足够信号”。

例如：

- 候选信道很干净，但路由器在该频段发射功率受限，覆盖可能变差。
- 高信道在某些地区允许更高 EIRP，覆盖可能更好。

### 4. 发射功率限制

不同 UNII 频段、不同国家 / 地区的 EIRP 限制不同。

可加入：

```text
maxEirpDbm
txPowerPenalty
```

这对覆盖范围判断很重要。

### 5. 客户端兼容性

不同终端对 DFS、高信道、160 MHz、Wi-Fi 6/7 的支持差异很大。

可加入配置：

```text
preferCompatibility = true
allowDfs = true / false
clientCapabilityProfile = legacy / normal / modern
```

如果有很多老设备，DFS 和高信道应额外扣分。

### 6. 802.11k/v/r 与自动信道行为

有些路由器会自动调整信道，Mesh 系统还可能做 steering。

如果 AP 自身会频繁自动换信道，工具的推荐应提醒用户关闭自动信道或固定信道后再验证。

### 7. 多 BSSID 去重

同一个物理 AP 可能广播多个 SSID，例如主 Wi-Fi、访客 Wi-Fi、IoT Wi-Fi。

如果这些 BSSID 属于同一个物理 AP，简单计数会高估 AP 密度。

未来可按以下规则去重：

- BSSID 前缀相近。
- SSID 相同或同厂商 OUIs。
- 信号强度、信道、能力完全一致。

### 8. 隐藏网络

隐藏 SSID 仍然会占用频谱。

当前工具会把隐藏 SSID 显示为 `<hidden>`，但无法判断其真实用途。

如果隐藏网络很多，应考虑轻微增加密度扣分。

### 9. 非 Wi-Fi 干扰

例如雷达、无线视频传输、部分工业设备等。

普通 Wi-Fi 扫描无法可靠发现这些干扰，需要频谱仪或网卡 monitor 模式。

### 10. 时间维度

一次扫描只是瞬时快照。

建议未来支持：

```text
scanIntervalSeconds
scanDurationMinutes
medianScore
p95Interference
```

通过多次扫描取中位数或高峰期分数，比单次结果更可靠。

## 推荐调权建议

如果你的目标是稳定低延迟：

```text
提高 DFS penalty
提高 strongSignalPenalty
提高 densityPenalty
降低 currentChannelBonus
```

如果你的目标是最高吞吐：

```text
降低 DFS penalty
提高 interferencePenalty
允许 DFS 信道胜出
优先选择 Load 更低的候选块
```

如果你的设备很多且有老设备：

```text
提高 DFS penalty
提高高信道或不常见信道的兼容性 penalty
优先 36 或 149 这类常见非 DFS 块
```

如果你在中国大陆使用：

```text
务必确认路由器国家 / 地区设置
优先使用设备明确允许的 5 GHz 信道
不要只按软件推荐强行配置法规不允许的信道
```

## 当前版本评分公式摘要

```text
loadPenalty =
    sum(rssiPenalty * sqrt(widthMHz / 80) * overlapRatio)
    + min(18, overlappingNetworks * 1.5 + max(0, overlappingNetworks - 3) * 2.0)
    + strongSignalPenalty

loadAfterStability = max(0, loadPenalty - stabilityBonus)

score = clamp(100 - loadAfterStability - dfsPenalty - regulatoryPenalty, 0, 100)
```

其中：

```text
strongSignalPenalty:
  RSSI >= -55 dBm: 10 * overlapRatio
  RSSI >= -65 dBm: 4 * overlapRatio
  else: 0

dfsPenalty:
  DFS + known country: 8
  DFS + unknown country: 11
  non-DFS: 0

regulatoryPenalty:
  unknown country: 2
  known country: 0

stabilityBonus:
  non-DFS: +4
  candidate contains current channel: +2
```

这个评分标准的核心取向是：

1. 优先避开强信号、宽带宽、重叠比例高的邻居 AP。
2. AP 数量会影响分数，但不会比强信号更重要。
3. DFS 可以胜出，但必须明显更干净。
4. 国别码未知时保守处理。
5. 最终输出保持 0 - 100，便于人工理解和后续调参。

## 路由器自动配置模式下的评分差异

当程序通过 `config.ini` 连接路由器并准备直接设置这台路由器的 5 GHz 信道时，评分上下文会做三处调整：

1. `countryCode` 使用路由器当前 `wireless.<radio>.country`，除非命令行显式传入 `--country`。
2. `currentChannel` 使用路由器当前 5 GHz radio 的信道，用于计算 `currentChannelBonus`。
3. 路由器自己管理的 5 GHz BSSID 会从干扰评分中排除。

这和普通模式不同。普通模式用于判断“新设备或新 AP 应该选哪个信道”，此时自家已有 AP 也是环境占用，所以应参与扣分。自动配置模式用于“给这台已连接的路由器换信道”，路由器当前 BSSID 不应被当成外部邻居，否则会把当前信道错误地扣重分，导致推荐结果反复摆动。

示例：

```text
Router current channel = 149
Router managed BSSID = ba:58:95:ad:26:93
Windows scan sees ABC / ba:58:95:ad:26:93 on an old cached channel
```

自动模式会将这个 BSSID 从 `Nearby networks` 展示和 `Overlap/Load` 评分里排除，但仍在 `Router wireless radios` 中展示路由器通过 SSH 返回的权威状态。

因此自动模式下的推荐含义是：

```text
在排除目标路由器自身信号之后，哪个 80 MHz 5 GHz 信道最适合这台路由器使用。
```
