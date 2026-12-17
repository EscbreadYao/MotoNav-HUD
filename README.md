# MotoNav HUD

MotoNav 是一套面向摩托车的 HUD（Head-Up Display）项目：圆屏端使用 ESP32-S3 驱动 1.75 英寸 466×466 AMOLED，手机端使用 Android + 高德地图/导航 SDK 获取定位与导航数据，两端通过低功耗蓝牙（BLE）连接，把转向、距离、路名、车速、限速/电子眼、车道、红绿灯、行程等信息显示在圆屏上。

仓库地址：<https://github.com/EscbreadYao/MotoNav-HUD>

> **许可提示：** 本仓库中项目权利人有权授权的自有代码、固件、脚本、文档及原创素材，按 [MotoNav 非商业使用条款](LICENSE.md) 提供，仅限个人非商业使用与学习交流；可按条款免费分享原版或修改版，但须保留本条款、原有版权声明及项目来源，并明确标注修改内容。未经项目权利人书面许可，禁止商业使用、倒卖源码/固件/安装包或付费打包。第三方组件、商标、字体、地图与天气等服务仍适用其各自的许可及服务条款。

本仓库是**源码快照**，包含两个子工程：

| 子工程 | 内容 |
| --- | --- |
| [`MotoNav-HUD-Android`](MotoNav-HUD-Android/) | Android 手机端，Kotlin 编写的纯 HUD 导航 App |
| [`MotoNav-Firmware-WS175-16MB`](MotoNav-Firmware-WS175-16MB/) | 微雪 1.75 英寸圆屏（ESP32-S3、16 MB Flash、8 MB PSRAM）固件，ESP-IDF 工程 |

仓库不包含编译产物、APK、固件成品包、发布签名密钥、高德 API Key 或预编译固件镜像；构建所需的 `sdkconfig`、`sdkconfig.defaults`、`partitions.csv`、`components/`、`libraries/` 等都在仓库中。

## 目录

- [子工程概览](#子工程概览)
- [版本号](#版本号)
- [硬件与软件要求](#硬件与软件要求)
- [构建与烧录](#构建与烧录)
- [首次连接](#首次连接)
- [仓库结构](#仓库结构)
- [已知差异与说明](#已知差异与说明)
- [许可与版权](#许可与版权)
- [安全提示](#安全提示)

## 子工程概览

### MotoNav-HUD-Android（手机端）

- 应用 ID：`com.yuminaga.motonav.hud`，版本名 `alpha.1.01.202612171531`，`minSdk 28`（Android 9），`targetSdk` / `compileSdk 35`，仅打包 `arm64-v8a`。
- **连接**：通过 BLE 扫描、连接和重连圆屏（使用 Nordic UART Service UUID，设备名 `MotoNav` / `MotoNav-XXXX`）；连接后显示圆屏状态与电量，并同步亮度、屏幕角度、夜间配色、预判提前量等设置。
- **导航**：高德定位、POI 搜索、摩托车/汽车算路、多路线选择、真实/模拟导航（可调速）与 TTS 语音播报。
- **HUD 同步**：实时看板显示转向箭头、距离、下一路名、车速、限速、红绿灯、车道和行程信息，并向圆屏下发纯 HUD 指令。
- **保活与 Key 配置**：前台服务在锁屏/后台时保持 BLE 连接和导航下发；内置高德 Key 配置页，可查看并复制包名与签名 SHA1，便于在高德开放平台绑定。
- **范围**：这是纯 HUD 导航端。不包含固件升级/OTA 页面，也不发送底图、音乐封面/歌词、来电、天气等扩展页面数据；连接后会通过 `#m,0` 等指令把圆屏锁定在纯 HUD 视图。

### MotoNav-Firmware-WS175-16MB（圆屏固件）

- **目标板**：微雪 ESP32-S3-Touch-AMOLED-1.75 标准版（不带 C 版），ESP32-S3，16 MB Flash，8 MB 八线（OPI）PSRAM；CO5300 QSPI AMOLED 466×466、CST9217 触摸、AXP2101 电源管理。引脚定义见 `main/MotoNav/pin_config.h`；压弯倾角/G 值页面使用 QMI8658 IMU（启动时自动探测，探测失败时该功能无数据）。
- **工程形态**：ESP-IDF 工程，树内自带 Arduino-ESP32 组件（`components/arduino`）和 GFX、SensorLib 等依赖（`libraries/`），不是 Arduino IDE 工程。
- **BLE 与配对**：广播名为 `MotoNav-XXXX`（XXXX 取蓝牙地址末尾字节），使用 Nordic UART Service（`6e400001-b5a3-f393-e0a9-e50e24dcca9e`）；首次配对时圆屏显示 6 位随机配对码，需要在手机上输入。
- **固件端功能**：导航 HUD、地图/巡航、车道/红绿灯/电子眼/事故提醒、音乐播放控制与封面歌词、iOS 来电（ANCS）、天气、压弯倾角/G 值、品牌开机动画、待机表盘、USB 投屏调试，以及 BLE / WiFi 热点 OTA（`.mnav`）接收等。这些扩展页面依赖手机端协议实现；仓库自带的 Android App 只覆盖纯 HUD 导航，且不包含 OTA 页面。
- **当前源码版本标识**：`FW_VERSION` 为 `v7.12.10-phone.9-zoom.1-cross.1-80M-ota.6-map.6-pro.1`（`main/MotoNav/src/core/FirmwareConfig.h`）；ESP-IDF 工程版本 `PROJECT_VER` 为 `7.12.10-ota.6-map.6-pro.1`（`CMakeLists.txt`）。旧文档中的 `7.12.10-ota.6-map.6-flashenc.1` 对应另一份交付包，见[已知差异与说明](#已知差异与说明)。

## 版本号

Android/手机端当前版本为 `alpha.1.01.202612171531`（构建/发布时间：2026-12-17 15:31，Asia/Shanghai）。版本格式为 `<channel>.<major>.<minor>.<YYYYMMDDHHMM>`（字段间使用单个英文句点）；`release`、`alpha`、`beta` 为相互独立的分支，不混用。

本仓库 Android/手机端后续 alpha 版本使用 `alpha.1.01.<发布时间>`，不要套用共享参考行 `alpha.3.27.<发布时间>`；Android 端与手机端相关版本引用必须保持一致。完整规则与参考版本行见 [AGENTS.md](AGENTS.md)。

固件端的 `FW_VERSION` 与 `PROJECT_VER` 是独立的固件标识（当前值见上文「子工程概览」），本次未随 Android/手机端版本调整而修改。

## 硬件与软件要求

| 项目 | 要求 |
| --- | --- |
| 圆屏硬件 | 微雪 ESP32-S3-Touch-AMOLED-1.75 标准版（不带 C 版）；ESP32-S3；16 MB Flash；8 MB 八线 PSRAM；CO5300 QSPI AMOLED 466×466；CST9217 触摸；AXP2101 PMIC。压弯倾角/G 值页面需要 QMI8658 IMU（固件启动时自动探测；探测失败时相关数据不可用）。 |
| 手机 | Android 9（API 28）及以上；`arm64-v8a`；支持 BLE；需要授予定位（含后台定位）、蓝牙（扫描/连接）、通知和前台服务相关权限；使用高德在线服务时需要联网。 |
| 高德开放平台 | 需要自行申请 Android Key，并绑定包名 `com.yuminaga.motonav.hud` 与 APK 签名 SHA1。Key 在 App 内填写并保存在本机，仓库不内置 Key。 |
| USB / 串口 | 用于圆屏刷机与调试；下文的 `COMx` 请替换为实际端口。 |
| 固件构建环境 | ESP-IDF 5.5.5（子工程 README 的要求；`部署说明.txt` 使用 ESP-IDF 5.5 的 esptool 4.13）；Python 3；建议在 PowerShell 中运行。 |
| Android 构建环境 | JDK 17；Android SDK Platform 35 及匹配的 Build-Tools；Android Gradle Plugin 8.7.3；Kotlin 2.0.21；Gradle 8.9 或更高（AGP 8.7.3 的最低要求）；或 Android Studio Ladybug（2024.2.1）及更新版本。首次构建需要联网拉取依赖。仓库**不带** Gradle Wrapper，没有 `gradlew`。 |

说明：

- 固件按 `sdkconfig` 使用 16 MB Flash。请保留仓库中的 `sdkconfig`，不要删除后只靠 `sdkconfig.defaults` 构建（后者仍选择 32 MB Flash，和硬件、打包脚本不一致）。
- 高德 SDK 通过 Maven 依赖 `com.amap.api:navi-3dmap-location-search` 引入，首次构建需要能访问 `settings.gradle.kts` 中配置的仓库（阿里云镜像、Google Maven、Maven Central）。

## 构建与烧录

### Android 手机端

在 `MotoNav-HUD-Android/` 目录中构建：

```powershell
cd MotoNav-HUD-Android
gradle :app:assembleDebug
```

生成的 APK 位于 `app/build/outputs/apk/debug/app-debug.apk`。也可以用 Android Studio 打开 `MotoNav-HUD-Android` 目录，等待 Gradle 同步后直接运行。

说明：

- 仓库没有 Gradle Wrapper；命令行构建需要本机已安装 Gradle（8.9+）并配置好 JDK 17 与 Android SDK。使用 Android Studio 时可以按 IDE 提示同步工程。
- `gradle :app:assembleRelease` 也存在，但 `app/build.gradle.kts` 中 release 构建类型复用本地 debug 签名，不是生产发布签名；仓库不含正式发布签名配置。
- 构建脚本会在 `.local/debug.keystore` 自动生成本地调试密钥库（已加入 `.gitignore`），不要提交到仓库。
- 首次启动需要按界面提示授予定位、蓝牙、通知等权限；未配置高德 Key 时会进入 Key 配置页。在高德开放平台创建 Android Key 时，使用 App 内显示的包名和签名 SHA1；保存后 App 会重启并注入 Key。

### 圆屏固件

在 ESP-IDF 5.5.5 的 PowerShell 环境中进入固件目录：

```powershell
cd MotoNav-Firmware-WS175-16MB
$env:IDF_COMPONENT_MANAGER = '0'
idf.py -D IDF_TARGET=esp32s3 build
```

工程已带目标芯片与配置，可直接使用仓库内的 `sdkconfig`。编译输出在 `build/`，应用镜像为 `build/motonav_map3.bin`（沿用工程原有的输出文件名）。

#### 打包首刷镜像与 OTA 包

构建完成后，在同一 ESP-IDF 环境中执行：

```powershell
python pack-firmware.py
# 或指定构建目录
python pack-firmware.py --build-dir .\build
```

`pack-firmware.py` 会读取 `build/flasher_args.json`，检查芯片为 ESP32-S3、Flash 布局恰为 `0x0 / 0x8000 / 0xE000 / 0x10000`、应用镜像位于 `0x10000`、含板型标记 `MNBOARD:WS175:OTA1` 且不超过 6 MB，然后调用 `python -m esptool` 合并整包（DIO、80 MHz、16 MB），并生成 OTA 包。输出位于 `dist/ws175-pro/`：

- `MotoNav-WS175-16MB-<时间戳>-full-0x0.bin`：从地址 `0x0` 烧录的整包镜像；
- `MotoNav-WS175-16MB-<时间戳>.mnav`：手机 OTA 用的应用包；
- `SHA256SUMS.txt`：以上两个文件的 SHA-256。

`build/` 与 `dist/` 已被 `.gitignore` 忽略。

### 烧录与部署

#### 开发/学习烧录（当前源码）

用 USB 连接圆屏后，可在 ESP-IDF 环境中按常规流程烧录，例如：

```powershell
idf.py -p COMx flash
```

也可以把 `pack-firmware.py` 生成的 `<...>-full-0x0.bin` 从地址 `0x0` 烧录。仓库当前 `sdkconfig` **未启用** Flash Encryption 和 Secure Boot，按当前源码构建的是明文开发镜像；请只在备用板/学习用途下验证，不要按旧 `flashenc.1` 交付包的加密预期使用它。烧录前请确认串口号和板型，首次构建结果建议先在备用板上验证。

> **关于旧 `部署说明.txt`：** 该文档描述的是另一份 `flashenc.1` 交付包，其中的首刷镜像、OTA 包和 bootloader 安全下载组件都不在本仓库中，**不要把它套用到当前源码快照**。当前源码的 `sdkconfig` 关闭了 Flash Encryption 与 Secure Boot，构建结果是明文开发镜像，无法复现该文档的加密首刷流程；如需加密部署，请使用与该文档配套的完整交付包并按其说明操作。

## 首次连接

1. 给圆屏烧录固件并开机，手机安装构建好的 APK。
2. 打开 App，按提示授予定位、蓝牙、通知等权限；按界面进入高德 Key 配置页，填写已绑定包名与签名 SHA1 的高德 Key 并保存。
3. App 会通过 BLE 扫描圆屏（设备名 `MotoNav` / `MotoNav-XXXX`）。首次配对时，圆屏会显示 6 位随机配对码，按手机系统提示输入该配对码完成绑定。
4. 在 App 内搜索目的地、选择路线并开始导航；圆屏进入纯 HUD 导航画面，App 顶部的状态与 HUD 看板会同步更新。亮度、角度、夜间配色、预判提前量和语音播报可在 App 内调节。

## 仓库结构

```text
MotoNav-HUD/
├── README.md                           # 本文件
├── AGENTS.md                           # 版本号规则
├── LICENSE.md                          # MotoNav 非商业使用条款（项目自有内容）
├── .gitignore                          # 构建/旧交付产物、本机配置、密钥等忽略规则
├── MotoNav-HUD-Android/
│   ├── build.gradle.kts                # AGP 8.7.3 / Kotlin 2.0.21
│   ├── settings.gradle.kts             # 仓库与模块配置
│   ├── gradle.properties
│   └── app/
│       ├── build.gradle.kts            # SDK 版本、依赖、本地 debug 签名
│       └── src/main/
│           ├── AndroidManifest.xml
│           ├── java/com/yuminaga/motonav/hud/   # BLE、导航、HUD 同步、Key 配置、前台服务
│           └── res/values/             # 字符串与主题
└── MotoNav-Firmware-WS175-16MB/
    ├── CMakeLists.txt                  # ESP-IDF 工程定义（项目名 motonav_map3）
    ├── sdkconfig                       # 当前构建配置（16 MB Flash；加密/Secure Boot 关闭）
    ├── sdkconfig.defaults              # 默认配置（仍为 32 MB Flash）
    ├── partitions.csv                  # NVS / OTA / app0 / app1 / FFat / coredump 分区
    ├── pack-firmware.py                # 合并首刷镜像、生成 .mnav 与 SHA256SUMS
    ├── README.md                       # 固件工程说明（部分内容早于当前源码）
    ├── 部署说明.txt                     # 旧 flashenc.1 交付包的部署说明
    ├── main/
    │   ├── CMakeLists.txt
    │   └── MotoNav/                    # MotoNav.ino、页面、地图、协议、资源与板级配置
    ├── components/arduino/             # 随工程携带的 Arduino-ESP32 组件
    └── libraries/                      # GFX_Library_for_Arduino、SensorLib、MotoNavIpcStackGuard
```

构建生成的 `build/`、`dist/`，Android 的 `.gradle/`、`build/`、`.local/` 等已在 `.gitignore` 中排除。

## 已知差异与说明

- **固件子工程文档早于当前源码。** [`MotoNav-Firmware-WS175-16MB/README.md`](MotoNav-Firmware-WS175-16MB/README.md) 与 [`部署说明.txt`](MotoNav-Firmware-WS175-16MB/部署说明.txt) 保留自旧的 `flashenc.1` 交付包。它们引用的 `prebuilt/motonav-map6-delivery-app.bin`、`bootloader_components/motonav_secure_download/`、`dist/delivery-app/`、`dist/source-app/`，以及 `python pack-firmware.py --source-app` 选项，在本仓库当前快照中均不存在。当前 `pack-firmware.py` 只支持 `--build-dir`，输出目录为 `dist/ws175-pro/`。
- **版本标识不同。** 当前源码的 `FW_VERSION` / `PROJECT_VER` 为 `...pro.1`（见上文）；旧文档写的 `7.12.10-ota.6-map.6-flashenc.1` 是另一份交付包。
- **当前 `sdkconfig` 关闭了 Flash Encryption 与 Secure Boot。** 按当前源码构建不会在首次启动时写入加密 eFuse，也不会得到部署说明中 `Flash Encryption: Enabled` / `JTAG: Permanently Disabled` 的结果。需要这些安全属性时，请使用与之对应的完整 `flashenc.1` 交付包，而不是本源码快照。
- **本 Android App 不是 OTA 客户端。** `部署说明.txt` 中“手机 App 的固件升级页面”不在本仓库；固件端实现 OTA 接收协议，但仓库没有提供对应的 OTA 手机端。本 App 只发送纯 HUD 导航指令。
- **`sdkconfig.defaults` 与 `sdkconfig` 不一致。** 前者仍选 32 MB Flash，后者为 16 MB；请保留并使用仓库自带的 `sdkconfig`。
- **没有预编译产物。** 仓库不含 APK、`.bin`、`.mnav` 或 `build/`/`dist/` 内容；相关生成物请按上述步骤自行构建，如需分发二进制建议使用 GitHub Releases。

## 许可与版权

本仓库中项目权利人有权授权的自有代码、固件、脚本、文档及原创素材，按 [MotoNav 非商业使用条款](LICENSE.md) 提供。该条款允许个人为非商业目的查看、下载、学习、编译、修改和自用，也允许免费分享原版或修改版；免费分享须保留本条款、原有版权声明及项目来源，明确标注修改内容，且不得附带商业收费、商业推广或变相获利条件。

未经项目权利人事先书面许可，禁止任何商业使用，包括但不限于：倒卖或收费提供源码、固件、安装包、打包工具及展示素材；以付费下载、会员、付费入群、激活收费等方式提供本项目或其修改版；收费代编译、代安装、代刷固件，或将本项目作为收费服务的一部分；将本项目预装、捆绑或用于硬件、整机、套件的销售，或作为商品卖点获利；更名、换标、删改来源声明后转售，或通过其他方式变相商业化。修改、重新签名、更换包名或重新包装不解除上述限制；其他使用方式及商业授权须另行取得书面许可。具体条款以 [LICENSE.md](LICENSE.md) 为准。

本项目自有内容不采用 MIT、Apache 等允许商业使用的许可。随仓库携带的第三方组件（如 Arduino-ESP32 组件、GFX_Library_for_Arduino、SensorLib 等）不属于上述条款的授权范围，各自保留其许可证及版权声明；相关许可文件保留在各自目录中（例如 `components/arduino/**`、`libraries/**` 下的 `LICENSE`、`license.txt`、`NOTICE` 等），使用前请查阅并遵守。高德 SDK 通过构建依赖 `com.amap.api:navi-3dmap-location-search` 获取，不在本仓库中再分发；高德 SDK 及地图、天气等数据服务须遵守高德开放平台等相关服务条款。

**素材与第三方权利：** 固件中包含部分品牌标识/商标、字体字形数据、动画与图标等素材，其中一些来自第三方或没有可追溯的来源/授权记录；相关商标、字体和素材的权利仍归各自权利人所有，不属于本条款的授权范围。公开再分发或商业使用前，请自行确认并取得这些素材所需的授权。

## 安全提示

本项目涉及骑行中的导航显示。刷机、调试、首次启用加密和更换固件请在停车状态下进行；实际骑行请遵守当地道路交通法规，不要在骑行中操作手机或圆屏。
