# MotoNav 1.75 固件源码

> [!WARNING]
> **本文件描述的是旧的 `flashenc.1` 交付包，与当前源码快照不一致。** 文中提到的 `prebuilt/motonav-map6-delivery-app.bin`、`bootloader_components/motonav_secure_download/`、`pack-firmware.py --source-app` 以及 `dist/delivery-app` / `dist/source-app` 在本仓库中均不存在；当前 `sdkconfig` 也未启用 Flash Encryption / Secure Boot。**请勿按本文件的加密/首刷说明操作当前源码构建的镜像。** 当前源码的构建、版本、烧录与已知差异以仓库根目录的 [README.md](../README.md) 为准。

工程版本为 `7.12.10-ota.6-map.6-flashenc.1`。适用标准微雪 1.75 英寸圆屏，ESP32-S3，16 MB Flash，8 MB 八线 PSRAM。

> **许可：** 本仓库自有代码、脚本、文档及原创素材按仓库根目录 [LICENSE.md](../LICENSE.md)（MotoNav 非商业使用条款）提供，仅限个人非商业使用与学习交流；第三方组件、商标、字体及素材仍适用各自的许可及服务条款。详见根目录 [README.md](../README.md#许可与版权)。

- `main/MotoNav/` 是应用源码，`components/` 和 `libraries/` 是编译所需的 Arduino 组件及依赖。
- `bootloader_components/motonav_secure_download/` 是启动程序的安全下载模式配置代码。Flash 加密和分区配置见 `sdkconfig`、`sdkconfig.defaults` 和 `partitions.csv`。
- `prebuilt/motonav-map6-delivery-app.bin` 是此前部署包在 `0x10000` 使用的原始应用镜像，应用显示版本为 `7.12.10-ota.6-map.6`。保留它可重新打包同一份应用。

本工程的应用源码来自本地 11 月 17 日的 map.6 Fixed 快照。重编应用显示 `flashenc.1`，其镜像与此前部署使用的原始应用镜像不同。当前只有此前部署所用应用的成品镜像，缺少该镜像对应的源码快照。原始应用镜像的 SHA-256 为 `f1642a79a402719e19da6d05f0109165e3a165a3a28f85c71bb56f5fb6cad108`。

## 编译

将本工程解压到较短的路径，在 ESP-IDF 5.5.5 PowerShell 中进入工程目录，运行：

```powershell
$env:IDF_COMPONENT_MANAGER = '0'
idf.py -D IDF_TARGET=esp32s3 build
```

工程已包含目标芯片与加固配置，可以直接使用包内的 `sdkconfig`。编译输出在 `build/`，应用镜像为 `build/motonav_map3.bin`（沿用工程的原有输出文件名）。ESP-IDF 和编译工具链需在本机安装。

## 生成首刷镜像和手机 OTA

在同一个 ESP-IDF 环境中运行以下两条命令中的一条：

```powershell
python pack-firmware.py
python pack-firmware.py --source-app
```

第一条命令将重编的启动程序和原始 map.6 应用镜像打包。第二条命令将重编的启动程序和重编应用打包。两种成品分别写入 `dist/delivery-app/` 和 `dist/source-app/`，每种包含 `FIRST-INSTALL-full-0x0.bin`、`AFTER-FIRST-INSTALL.mnav` 和 `SHA256SUMS.txt`。

两种首刷文件都使用 DIO、80 MHz、16 MB 启动参数和相同的分区布局。原始 map.6 应用镜像保留其原有的 32 MB 镜像头标记，重编应用使用工程的 16 MB 配置。

## 首刷与验证

见包内的《部署说明.txt》。首次启动会开启 Release 模式的 XTS-AES-256 Flash 加密，永久关闭引脚 JTAG 和 USB JTAG，并将 ROM 下载切换到安全模式。正式部署前用同型号备用板走完首次启动、配对和手机 OTA 验证。已完成首次部署的圆屏日常更新走手机 OTA。
