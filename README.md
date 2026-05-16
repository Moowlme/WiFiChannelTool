# WiFiChannelTool

Windows/Linux cross-platform 5 GHz Wi-Fi channel analyzer for 80 MHz channel planning.

The tool scans nearby Wi-Fi networks, estimates channel overlap and interference, considers signal strength, bandwidth, DFS/regulatory constraints, and prints a channel recommendation.

## Build

```powershell
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

### Build Qt GUI with Conan

```powershell
conan install . --output-folder=build-conan-shared --build=missing -s build_type=Release -s compiler.cppstd=20
cmake -S . -B build-qt-shared -G "Visual Studio 18 2026" -A x64 -DCMAKE_TOOLCHAIN_FILE=build-conan-shared\conan_toolchain.cmake -DWIFI_TOOL_BUILD_QT=ON
cmake --build build-qt-shared --config Release
ctest --test-dir build-qt-shared -C Release --output-on-failure
```

To create a double-clickable folder, run CMake install:

```powershell
cmake -S . -B build-qt-shared -G "Visual Studio 18 2026" -A x64 -DCMAKE_TOOLCHAIN_FILE=build-conan-shared\conan_toolchain.cmake -DWIFI_TOOL_BUILD_QT=ON -DCMAKE_INSTALL_PREFIX=dist\WiFiChannelTool
cmake --build build-qt-shared --config Release
cmake --install build-qt-shared --config Release
```

Then double-click `dist\WiFiChannelTool\wifi-channel-gui.exe`.

The install folder includes the GUI, CLI, Qt runtime DLLs/plugins, docs, `tools\plink.exe` when present, and local `config.ini` when present.

By default, the analyzer uses `CN` when no explicit country code or router country can be read. Scoring weights are configurable; the default value for each weight is `1.0`.

Backend integration details are documented in `BACKEND_API_CN.md`.

## Run

```powershell
.\build\wifi-channel-tool.exe
.\build\wifi-channel-tool.exe --sample
.\build\wifi-channel-tool.exe --input sample\scan.json
.\build\wifi-channel-tool.exe --country CN
```

If `config.ini` exists beside the executable or in the current working directory, running the program with no mode becomes the router automation flow:

1. SSH to the configured router.
2. Read the router 5 GHz radio channel, country code, HT mode, and managed BSSID.
3. Refresh and scan nearby Wi-Fi networks.
4. Use the router country code for regulatory scoring.
5. Exclude the router's own 5 GHz BSSID from interference scoring.
6. Apply the recommended 80 MHz primary channel through OpenWrt UCI.

## Router control

For GL.iNet/OpenWrt routers, the tool can read and apply the recommended 5 GHz channel through SSH/UCI.

Windows uses `plink.exe`. Put it at `tools\plink.exe`, or set `WIFI_PLINK_PATH`.

Create a local `config.ini` from `config.example.ini`:

```ini
[router]
router_ip=192.168.8.1
router_user=root
router_password=your-router-admin-password
router_hostkey=SHA256:your-plink-host-key
plink_path=tools\plink.exe
auto_apply=true

[scoring]
weight_interference=1.0
weight_density=1.0
weight_strong_signal=1.0
weight_dfs=1.0
weight_regulatory=1.0
weight_stability=1.0
```

`config.ini` is ignored by git because it contains credentials. The `router_hostkey` value is recommended for non-interactive Plink use; it pins the SSH host key so the tool can run safely in batch mode.

```powershell
$env:WIFI_ROUTER_PASSWORD="your-router-admin-password"
$env:WIFI_ROUTER_HOSTKEY="SHA256:..."

.\build-msvc-nmake\wifi-channel-tool.exe --country CN --router-read --no-pause
.\build-msvc-nmake\wifi-channel-tool.exe --country CN --router-apply --no-pause
```

`--router-apply` sets the selected 5 GHz `wifi-device` channel and country, keeps 80 MHz mode when possible, commits `wireless`, and reloads Wi-Fi. The tool prints only radio/channel/country/HT mode and does not print Wi-Fi keys.

## GUI

The Qt Widgets GUI target is `wifi-channel-gui`. It provides:

- Router host/user/password/host-key input and local config saving.
- Router 5 GHz radio status display.
- Nearby network table.
- 80 MHz candidate score table and bar chart.
- Wi-Fi analyzer style occupancy chart with 2.4G/5.2G/5.5G/5.8G tabs, RSSI curves, per-channel load counts, and the recommended 80 MHz block.
- Scan/analyze and apply-recommended-channel actions.
- A sample-data mode for UI testing without touching real Wi-Fi or router settings.

On Linux:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/wifi-channel-tool
```

## Platform notes

- Windows scanner requests a fresh scan through the Native WLAN API, reads BSS entries with `WlanGetNetworkBssList`, and parses HT/VHT operation information elements for channel width.
- Linux scanner tries `nmcli -t -f SSID,BSSID,CHAN,FREQ,SIGNAL,RATE,SECURITY dev wifi list --rescan yes`, then uses `iw reg get` for country code when available.
- Windows still does not expose regulatory country code through the WLAN API; use `--country CN` or another country code when you want explicit regulatory filtering.

## Input JSON

`--input` accepts a small JSON shape:

```json
{
  "country": "US",
  "currentChannel": 149,
  "networks": [
    {"ssid": "Home", "bssid": "00:11:22:33:44:55", "channel": 149, "frequencyMHz": 5745, "signalDbm": -44, "widthMHz": 80}
  ]
}
```

## Documentation

- `TECHNICAL_DETAILS.md`: project architecture and implementation notes.
- `SCORING_STANDARD.md`: detailed scoring model, current factors, and future factors worth adding.
