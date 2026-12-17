# MotoNav HUD

> 从 MotoNav 中裁剪出来的**纯 HUD 版本**——手机负责算路，ESP32 圆屏只负责显示。代码精简、协议清晰，适合想学习 **BLE GATT / ESP32-S3 圆屏 / 高德导航 SDK** 的同学。

![MotoNav HUD 产品介绍图](docs/images/01-hud-banner.jpg)

*微雪 1.75 英寸圆屏实时显示转向、距离、车速与剩余里程——手机算路、BLE 传输、圆屏只管显示。*

> **许可提示：** 本仓库中项目权利人有权授权的自有代码、固件、脚本、文档及原创素材，按 [MotoNav 非商业使用条款](LICENSE.md) 提供，仅限个人非商业使用与学习交流；可按条款免费分享原版或修改版，但须保留本条款、原有版权声明及项目来源，并明确标注修改内容。第三方组件、商标、字体、地图等服务仍适用其各自的许可及服务条款。

**待机画面**：未连接导航时，圆屏显示时钟、电量与蓝牙状态，是一块常亮的仪表盘。

![MotoNav HUD 圆屏待机画面](docs/images/01b-hud-standby.jpg)

---

## 目录

- [它能做什么](#它能做什么)
- [系统结构](#系统结构)
- [仓库结构](#仓库结构)
- [一、编译固件并烧录](#一编译固件并烧录)
- [二、编译安装安卓 App](#二编译安装安卓-app)
- [三、申请并配置高德 Key](#三申请并配置高德-key)
- [四、蓝牙配对与连接](#四蓝牙配对与连接)
- [五、导航操作](#五导航操作)
- [六、BLE 指令协议速查](#六ble-指令协议速查)
- [常见问题](#常见问题)
- [学习要点](#学习要点)
- [版本号](#版本号)
- [许可与版权](#许可与版权)

---

## 它能做什么

- **纯 HUD 显示**：固件在代码层面已移除底图/风格主题、音乐/歌词/封面、天气、来电、OTA 和投屏，只保留导航所需的大箭头、车道、进度环、文字图与状态栏；App 仍兼容下发 `#m,0`，固件会忽略它，不再依赖命令切换视图。
- **实时导航同步**：转向箭头（含真实路口角度）、剩余距离、下一路名、车速、限速/电子眼、红绿灯距离、车道线、行程统计，全部实时推送到圆屏。
- **摩托车 / 汽车双模式**：摩托模式默认避开高速与限行策略。
- **真实导航 + 模拟导航**：模拟导航支持 60 / 100 / 120 km/h 调速，没有 GPS 也能完整演示。
- **10 Hz 平滑推算**：两次高德回调之间按车速外推距离，HUD 数字连续跳动，不卡顿。
- **圆屏可调**：亮度、旋转角度、路口预判提前量、日夜配色、语音播报开关。
- **不内置任何密钥**：高德 Key 由使用者自行申请，运行时填入并保存在本机。
- **完整应用图标**：沿用 MotoNav 的鹦鹉导航徽章，适配 Android 8.0+ 自适应图标。

## 系统结构

```mermaid
flowchart LR
    A[高德云服务器<br/>定位 / 搜索 / 算路] -->|网络| B[安卓手机<br/>MotoNav HUD App]
    B -->|BLE GATT 通知/写入| C[ESP32-S3 圆屏<br/>MotoNav 固件]
    C -->|U,1 / CAP 握手确认| B

    subgraph 手机端
        B1[MainActivity<br/>界面与搜索] --> B2[HudNavEngine<br/>导航与 10Hz 推算]
        B2 --> B3[HudBleLink<br/>BLE 链路与重连]
        B3 --> B4[HudService<br/>前台保活]
    end

    B --- B1
    C --> D[1.75 英寸圆屏<br/>纯 HUD 画面]
```

手机只做两件事：**调用高德 SDK 拿到导航数据** 和 **把数据翻译成简单文本指令经 BLE 发出**。圆屏固件不联网、不依赖高德，只解析指令并绘制——这正是"裁剪版"的精髓：两端解耦，协议只有几十条文本命令。

## 仓库结构

```
MotoNav-HUD/
├── README.md                      # 本文件
├── LICENSE.md                     # MotoNav 非商业使用条款
├── AGENTS.md                      # 版本号规则
├── .gitignore                     # 构建产物与本机配置忽略规则
├── MotoNav-Firmware-WS175-16MB/   # ESP32-S3 圆屏固件（ESP-IDF 工程）
│   ├── main/MotoNav/              # 应用源码（含 src/connectivity、src/protocol 等）
│   ├── components/ libraries/     # Arduino 兼容组件与依赖
│   ├── sdkconfig                  # 已关闭 Flash 加密 / Secure Boot，便于学习烧录
│   └── build/                     # 本地编译产物（motonav_map3.bin 等，不入库）
├── MotoNav-HUD-Android/           # 安卓 App（Kotlin / Gradle）
│   └── app/src/main/java/com/yuminaga/motonav/hud/
│       ├── MainActivity.kt        # 主界面、POI 搜索、路线选择与导航按钮
│       ├── HudNavEngine.kt        # 高德导航引擎、距离推算、指令生成
│       ├── HudBleLink.kt          # BLE 扫描/连接/配对校验/写队列/断线重连
│       ├── HudService.kt          # 前台保活服务
│       ├── KeySetupActivity.kt    # 高德 Key 配置页（复制包名与 SHA1）
│       ├── AmapKeys.kt            # Key 本地存储、隐私合规、SDK 注入
│       └── TextImage.kt           # 路名/底部信息位图渲染与分包
└── docs/images/                   # 本文档配图
```

---

## 一、编译固件并烧录

**环境**：ESP-IDF 5.5.x（Python 3.11）、目标芯片 ESP32-S3、16 MB Flash、8 MB PSRAM。工程面向微雪 1.75 英寸圆屏（WS175）。

```powershell
# 进入固件工程目录后
$env:IDF_COMPONENT_MANAGER = '0'
idf.py -D IDF_TARGET=esp32s3 set-target esp32s3
idf.py build

# 连接圆屏后烧录（COM4 换成实际串口）
idf.py -p COM4 flash monitor
```

应用镜像输出在 `build/motonav_map3.bin`。

> **加密说明**：仓库内的 `sdkconfig` 已关闭 Flash 加密与 Secure Boot，方便学习与反复烧录。工程原始部署版本使用 XTS-AES-256 Flash 加密，正式产品请自行开启并走首次启动验证流程。

**首次上电**：圆屏会显示待机画面与蓝牙名 `MotoNav-XXXX`（`XXXX` = 蓝牙地址末两个字节，每台设备不同）。

## 二、编译安装安卓 App

**环境**：JDK 17、Android SDK 35、Gradle 8.10.2 或更高（仓库当前未带 Gradle Wrapper，需要本机安装 Gradle，或使用 Android Studio 打开工程）。

```powershell
cd MotoNav-HUD-Android
gradle :app:assembleDebug       # 输出 app/build/outputs/apk/debug/app-debug.apk
gradle :app:assembleRelease     # 输出 app/build/outputs/apk/release/app-release.apk
```

安装：

```powershell
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

> 若手机上装过老版本 MotoNav 且包名不同，先 `adb uninstall <旧包名>` 再安装，避免冲突。本 App 包名为 `com.yuminaga.motonav.hud`。
>
> 签名使用工程内 `.local/debug.keystore`（首次构建自动创建）。**换机器/换签名后 SHA1 会变，高德 Key 需要重新绑定**，详见下一节。

## 三、申请并配置高德 Key

App 首次启动会自动打开 Key 配置页；之后也可从主界面右上角 **高德 Key** 进入。App **不内置任何 Key**，必须自己申请。

![高德 Key 配置页](docs/images/02-amap-key.png)

配置页会直接显示本机的**包名**和**签名 SHA1**，旁边有"复制"按钮——申请 Key 时把它们粘到高德控制台即可。

### 申请步骤

```mermaid
flowchart TD
    A[打开高德开放平台<br/>console.amap.com] --> B[注册/登录开发者账号]
    B --> C[创建应用<br/>填写应用名称]
    C --> D[添加 Key<br/>选择「Android 平台」]
    D --> E[填写包名<br/>com.yuminaga.motonav.hud]
    E --> F[填写发布/调试签名 SHA1<br/>从 App 配置页复制]
    F --> G[勾选所需服务<br/>搜索 / 导航 / 定位]
    G --> H[生成 32 位 Key]
    H --> I[粘贴回 App 配置页<br/>点「保存并生效」]
    I --> J[App 自动重启<br/>注入地图/定位/搜索/导航 SDK]
```

需要开通的服务：**高德地图 SDK、定位 SDK、搜索 SDK、导航 SDK**（本项目用的是 `navi-3dmap-location-search` 聚合包）。

**常见问题**：

- 搜索报"错误码 1001/1002"，或定位一直转圈 → 多半是 **SHA1 与签名不一致**，或 Key 未勾选对应服务。
- 用 `assembleRelease` 出的包 SHA1 与 debug 包不同 —— 配置页显示的就是当前安装包的真实 SHA1，以它为准。
- Key 保存在本机 `SharedPreferences`，清除 App 数据后需重新填写。

## 四、蓝牙配对与连接

App 启动后自动扫描并连接圆屏：按服务 UUID `6e400001-b5a3-f393-e0a9-e50e24dcca9e` 过滤，**优先重连上次成功连接的设备**，否则选信号最强的 `MotoNav-*`。

### 配对流程

```mermaid
sequenceDiagram
    participant App as 手机 App
    participant OS as 安卓蓝牙
    participant Dev as MotoNav 圆屏

    App->>Dev: 扫描并发现 GATT 服务
    App->>Dev: 建立 LE 连接
    Dev->>App: 发起配对请求（屏幕显示 6 位配对码）
    App->>OS: 弹出「蓝牙配对请求」对话框
    Note over App,Dev: 在手机弹窗输入圆屏上显示的配对码
    OS->>Dev: 完成 LE Secure Connections 配对
    Dev->>App: 通知 U,1 / CAP,BLD,1（加密通道就绪）
    App->>App: verified = true
    App->>Dev: 协商 MTU 517 + 2M PHY
    App->>Dev: 下发 #m,0（纯 HUD 固件忽略，兼容旧 App）
    Dev->>App: V,<电量> 状态回报
    App->>App: 状态灯变绿，显示「已连接（纯 HUD 模式）」
```

![系统蓝牙配对请求弹窗](docs/images/04-bt-pair-request.png)

配对成功后，App 顶部状态条变绿并显示 `已连接 MotoNav-XXXX（纯 HUD 模式）` 与圆屏电量。

### ⚠️ 连不上？先查旧配对记录

这是最常见的坑：手机系统蓝牙里残留了**多个同名旧设备**，App 优先重连了已经不存在的旧记录，导致一直卡在"正在连接"。

![系统蓝牙设置里残留的多条 MotoNav 旧配对](docs/images/03-bt-old-pairs.png)

处理方法：

1. 打开手机 **设置 → 蓝牙**，在"已配对的设备"里找到所有 `MotoNav-*` 条目。
2. 逐条点齿轮图标 → **取消配对 / 忽略此设备**。
3. 重启手机蓝牙（或强制停止蓝牙后重新打开），清除僵死连接。
4. 重新打开 App，让它扫描当前真实设备；按圆屏上显示的配对码完成配对。

> 圆屏固件仅在**开机配对窗口内**或**尚无任何配对记录**时允许新配对。若圆屏已被其他手机绑定，需先在该手机上取消配对，或按圆屏说明清除绑定记录后重启。

## 五、导航操作

![App 待机界面](docs/images/05-app-standby.png)

### 操作步骤

```mermaid
flowchart TD
    A[选 摩托车 / 汽车 模式] --> B[在输入框输入目的地<br/>如 coffee]
    B --> C[点「搜索」]
    C --> D[点选一个 POI 结果]
    D --> E[高德算路<br/>列出多条路线]
    E --> F[点选路线卡片]
    F --> G{怎么导航?}
    G -->|真实导航| H["点「开始导航」<br/>NaviType.GPS"]
    G -->|模拟导航| I["点「模拟导航」<br/>NaviType.EMULATOR"]
    H --> J[圆屏自动切到 HUD 画面<br/>实时同步转向/距离/车速]
    I --> J
    I --> K[可调模拟速度 60/100/120 km/h]
    J --> L[点「结束 HUD 导航」退出]
```

![算路完成，出现开始导航与模拟导航按钮](docs/images/06-route-ready.png)

算路成功后，路线卡片会显示 **方案名 / 用时 / 里程 / 红绿灯数**，点卡片选中路线后再点导航按钮。

**模拟导航**非常适合没有 GPS 的室内演示：不用真的骑车，高德会沿规划路线虚拟行进，圆屏上的箭头、距离和车速会同步变化（本 README 顶部实拍图即模拟导航中拍摄）。

**真实导航**需要定位权限与网络；App 用前台服务保活并持有 WakeLock，锁屏后仍持续推送。

### 圆屏 HUD 快捷调节

主界面底部"圆屏 HUD 调节"卡片：

| 项目 | 说明 |
| --- | --- |
| 亮度 | 滑块实时下发 `#b,<值>`，自动保存到本机 |
| 角度 | `-1° / +1° / +90° / 归零`，用于物理安装角度微调 |
| 路口预判 | `关 / 0.3s / 0.6s`，提前量越大，转向提示越早 |
| 配色 | 日间 / 夜间 HUD 配色切换 |
| 语音播报 | 系统 TTS 不可用时自动回退到高德内置语音 |

## 六、BLE 指令协议速查

链路为 Nordic UART 风格 GATT：Service `6e400001-...`，写入特征 `6e400002-...`，通知特征 `6e400003-...`。所有指令为 **UTF-8 文本**，单次写入不超过 MTU-3 字节，图片按 10 字节头分包。

| 指令 | 含义 |
| --- | --- |
| `#m,0` | 兼容旧版 App；纯 HUD 固件忽略，不切换视图 |
| `#NW,1` | 进入导航态 |
| `#v,<km/h>` | 当前车速 |
| `L,<米>[,<角度>]` / `R,...` | 左/右转及距离（角度为路口真实转角） |
| `SL,<米>` / `SR,<米>` | 左/右斜转 |
| `S,<米>` / `A,<米>` | 直行 / 到达终点 |
| `#g,<米>` | 前方红绿灯距离 |
| `#k,<限速>,<米>` | 电子眼测速点 |
| `#j,<车道数据>` | 车道线（十六进制编码） |
| `#e,<剩余米>,<ETA>,<红绿灯数>` | 行程信息 |
| `#b,<10-255>` / `#D<角度>` / `#n,0` 或 `#n,1` | 亮度 / 旋转 / 日夜 |
| `#L<毫秒>` | 路口预判提前量 |
| `#y,0` 或 `#y,1` / `#x,0` 或 `#x,1` | 偏航重算 / GPS 弱信号 |
| `#O<里程>/<分钟>/<最高速>` / `#NA,1` | 到达后的行程统计 / 到达触发 |
| `C` / `P` | 清除导航 / 2 秒心跳 |
| `B<槽位>...` | 路名与底部信息灰度图分包 |

圆屏回给手机的握手/状态通知：`U,1`、`CAP,*`、`V,<电量>,<充电>,...`、`BAT,*`。手机只有收到这些才认为链路 `verified`，之后才允许写入——这也是防止"连上但不显示"的关键门控（`HudBleLink.send()` 中的 `if (!ready || !verified) return`）。

## 常见问题

| 现象 | 排查 |
| --- | --- |
| 蓝牙一直"正在连接" | 系统蓝牙里残留多条 `MotoNav-*` 旧配对，见[第四节](#四蓝牙配对与连接) |
| 配对弹窗输入码后仍断开 | 圆屏可能已绑定其他手机；清旧绑定后再配 |
| 搜索失败、定位转圈 | 高德 Key 的 SHA1/包名不匹配，或服务未勾选 |
| 连上了但圆屏不切导航 | 等状态灯变绿（`verified`），再启动导航；先看 App 同步看板是否跳动 |
| 模拟导航距离不动 | 确认点中的是"模拟导航"按钮（`NaviType.EMULATOR`），并检查模拟速度设置 |
| 锁屏后断连 | 允许电池优化白名单与通知权限，保持前台服务运行 |

## 学习要点

1. **协议解耦**：两端只靠文本指令通信，改手机端 UI 不影响固件，反之亦然。
2. **BLE 工程化**：服务 UUID 扫描、优先重连、配对校验、MTU/2M PHY 协商、写队列去重与超时保护、心跳与自动重连——`HudBleLink.kt` 是一个完整的实战样例。
3. **导航数据降噪**：高德回调 1~2 Hz，HUD 要 10 Hz 平滑；`HudNavEngine.kt` 用线性外推 + 状态去重实现"丝滑"显示。
4. **合规注入**：高德 SDK 要求先声明隐私合规再注入 Key，`AmapKeys.apply()` 统一处理，且不把密钥编进 APK。
5. **裁剪思路**：从完整项目里只保留"显示"这一条主线，删除底图/歌词/来电/OTA 等分支，代码量与流量都大幅下降。

## 版本号

Android/手机端当前版本：`alpha.1.03.202612171726`（构建/发布时间：2026-12-17 17:26，Asia/Shanghai）。版本字符串格式为 `<channel>.<major>.<minor>.<YYYYMMDDHHMM>`（字段间使用单个英文句点）；`release`、`alpha`、`beta` 为相互独立的版本线。后续 Android/手机端 alpha 版本使用 `alpha.1.03.<发布时间>`；完整规则与参考版本行见 [AGENTS.md](AGENTS.md)。

固件端使用独立版本标识：`FW_VERSION` 当前为 `v1.0-hud-pure`，`PROJECT_VER` 为 `7.12.10-ota.6-map.6-pro.1`；它们不随 Android/手机端 alpha 版本递增。

## 许可与版权

本仓库中项目权利人有权授权的自有代码、固件、脚本、文档及原创素材，按 [MotoNav 非商业使用条款](LICENSE.md) 提供。该条款允许个人为非商业目的查看、下载、学习、编译、修改和自用，也允许免费分享原版或修改版；免费分享须保留本条款、原有版权声明及项目来源，明确标注修改内容，且不得附带商业收费、商业推广或变相获利条件。

未经项目权利人事先书面许可，禁止任何商业使用，包括但不限于：倒卖或收费提供源码、固件、安装包、打包工具及展示素材；以付费下载、会员、付费入群、激活收费等方式提供本项目或其修改版；收费代编译、代安装、代刷固件，或将本项目作为收费服务的一部分；将本项目预装、捆绑或用于硬件、整机、套件的销售，或作为商品卖点获利；更名、换标、删改来源声明后转售，或通过其他方式变相商业化。修改、重新签名、更换包名或重新包装不解除上述限制；其他使用方式及商业授权须另行取得书面许可。具体条款以 [LICENSE.md](LICENSE.md) 为准。

本项目自有内容不采用 MIT、Apache 等允许商业使用的许可。随仓库携带的第三方组件（如 Arduino-ESP32 组件、GFX_Library_for_Arduino、SensorLib 等）不属于上述条款的授权范围，各自保留其许可证及版权声明；相关许可文件保留在各自目录中（例如 `components/arduino/**`、`libraries/**` 下的 `LICENSE`、`license.txt`、`NOTICE` 等），使用前请查阅并遵守。高德 SDK 通过构建依赖 `com.amap.api:navi-3dmap-location-search` 获取，不在本仓库中再分发；高德 SDK 及地图等数据服务须遵守高德开放平台等相关服务条款。

**素材与第三方权利：** 仓库中的品牌标识/商标、字体字形数据与图标等素材（如应用图标、文档配图、固件字体数据）可能来自第三方，或缺少可追溯的来源/授权记录；相关商标、字体和素材的权利仍归各自权利人所有，不属于本条款的授权范围。公开再分发或商业使用前，请自行确认并取得这些素材所需的授权。

本项目仅供个人非商业学习与交流。高德地图 SDK 与相关商标归高德软件有限公司所有；使用时请遵守各平台的服务条款与密钥管理规范。
