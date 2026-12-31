**固件配置** `standard` · USB Printer PCL5 PS Brother ESP 32 · 31/12/2026

[firmware.bin](firmware.bin) · [manifest.json](manifest.json) · [SHA256SUMS](SHA256SUMS)

# AirPrint ESP（ESP32-S3 N16R8）

[Tiếng Việt](README.md) | [English](README.en.md) | **简体中文**

**当前版本：31/12/2026（2026 年 12 月 31 日）**

将 USB 打印机接入 ESP32-S3，即可在局域网中通过 AirPrint、IPP 或网页打印。完成配置后，日常打印无需电脑常开。请先按打印机型号选择固件，再连接开发板。

[项目主页](https://github.com/marion001/ESP32s3_N16R8-AirPrint) · [浏览器刷机工具](https://marion001.github.io/ESP32s3_N16R8-AirPrint/) · [反馈问题](https://github.com/marion001/ESP32s3_N16R8-AirPrint/issues)

## 31/12/2026 版 · USB 自动重连

所有六种固件都会在已识别的打印机断开 3 秒后检查 USB，随后每 2 秒检查一次。若端口为空，ESP32 将重启端口，并每隔 30 秒重试。打印、扫描或 OTA 更新期间暂停恢复。HP P1102/P1102w 还支持 20 秒的 Smart Install 超时处理。

## 29/12/2026.1 版 · Wi-Fi Mesh

- 启动或重新连接时，ESP32 会扫描 2.4 GHz 信道，优先连接同名网络中信号最强的接入点。
- 打开 **Wi-Fi → Wi-Fi Mesh**，可查看 SSID、BSSID、信道和 RSSI。点击 **查找信号最强的接入点** 可立即检查。切换时 Wi-Fi 可能短暂中断。
- 默认开启自动切换，每 30 秒检查一次。信号低于 −72 dBm 持续 90 秒后，设备会寻找网络名称和安全模式相同、信号至少强 10 dB 的接入点。自动扫描间隔至少 5 分钟。打印、扫描文档或 OTA 更新期间会避免切换。
- 设置在重启后仍然有效。关闭自动切换后，重新连接时仍会优先选择信号强的接入点。DHCP 和静态 IP 设置保持不变。

## 2026 年 12 月 29 日更新

- **惠普 LaserJet P1102 / P1102w**：请选择 `hp` 固件。识别到打印接口（`03f0:002a` 或 `03f0:092a`）后，ESP32 在空闲时每 60 秒及打印前查询 USB 状态。轮询可能影响节能模式。
- **USB 恢复**：断开后先等待 3 秒，确认端口空闲后尝试重启 USB 端口。新任务可等待最多 30 秒，不会自动重发已部分传输的文档。如果打印机已关机或仍然离线，请检查电源、数据线和 `/diagnostics` 日志。此功能仍需实机验证。
- **所有固件**：将 `web_reboot` 任务的栈空间从 2 KB 增至 6 KB，以降低栈溢出风险。USB 断开后，诊断报告不再将设备显示为已支持。

## 2026 年 12 月 28 日更新

- 六个固件版本的主界面均新增简体中文。点击侧栏的 **中文**，浏览器会记住选择。点击 **VI | EN** 可切换回越南语，再次点击切换到英语。部分设备返回的原始消息可能保留原文。
- 为 HP LaserJet M1005 增加 Windows RAW 9100 兼容处理。ESP32 在传输过程中修正特定的 XQX 纸张参数和重复的 JBIG 块头，无需在电脑上另开转发程序。此修改不改变 AirPrint 和网页上传的分辨率。
- 感谢 [Juephy](https://github.com/Juephy/hp-m1005-airprint-zh/tree/acbd17ded8695f654cf24a552651f58a5c83a5eb) 提供界面翻译和 [问题 #4](https://github.com/marion001/ESP32s3_N16R8-AirPrint/issues/4) 的分析。原作者验证的是电脑转发方案。本项目在 ESP32 上直接处理数据，已通过软件测试，仍需实机验证。

## 选择固件

每次选择一个配置。目录名代表固件系列，例如 M1005 应下载 `hp/p1006`，而非 P1008 专用版。各配置中的部分驱动会重复出现，项目共包含 70 个不同的驱动。

| 固件配置 | 适用机型和协议 | 下载 |
|---|---|---|
| `canon` | 佳能 CAPT 黑白激光机，如 LBP2900、3000、3300、3010、3100、6000、6020 | [Canon LBP](../../../firmware/canon/lbp2900/) |
| `pixma` | 佳能 PIXMA，支持部分 MG、MP、MX、E、TS、iP 和 G 系列。部分多功能机支持 eSCL 扫描 | [Canon PIXMA](../../../firmware/canon/pixma/) |
| `hp` | 惠普 LaserJet M1005、P1005、P1006、P1007、P1008、P1102、P2035 等，涵盖 XQX、ZjStream 和 P2035 的 PCL5 驱动 | [HP 综合版](../../../firmware/hp/p1006/) |
| `hp_p1008` | 惠普 LaserJet P1008 专用实验版，USB ID 为 `03f0:4917` | [HP P1008](../../../firmware/hp/p1008/) |
| `standard` | 兄弟 brlaser、爱普生 L3210 和 LQ 系列、惠普 P2035，以及部分 PCL、PostScript 和 PWG Raster 打印机 | [通用办公版](../../../firmware/standard/generic/) |
| `thermal` | 标签和小票打印机，支持 TSPL、ZPL、EPL2、CPCL、EZPL、Brother QL 和 ESC/POS | [热敏打印版](../../../firmware/thermal/tspl-escpos/) |

请核对[英文版机型列表](README.en.md)中的型号、USB ID 和协议。仅支持 PCL XL、佳能 UFR II 或三星 SPL 的打印机无法直接使用这些内置驱动。需要其他驱动或多台打印机时，可参考 [AirPrint-Linux-Server](https://github.com/marion001/AirPrint-Linux-Server)。

## 硬件与首次安装

1. 准备 ESP32-S3 N16R8 开发板（16 MB Flash、8 MB 八线 PSRAM）、稳定的 5 V 电源和支持数据传输的 USB 线。刷机使用 UART 接口，打印机连接 USB OTG 接口。
2. 用电脑上的 Chrome 或 Edge 打开[网页刷机工具](https://marion001.github.io/ESP32s3_N16R8-AirPrint/)，选择对应固件和串口，点击 **Install Firmware**。若无法进入下载模式，按住 BOOT，点按 RST，再松开 BOOT。
3. 通过浏览器的 Improv Serial 配网，或连接开发板的 `AirPrint-ESP-XXXX` 热点，打开 `http://192.168.4.1/setup`，选择 2.4 GHz Wi-Fi 并保存。
4. 手机或电脑连接同一局域网。若搜不到打印机，检查路由器是否开启了客户端隔离。在路由器中查看开发板 IP，访问 `http://<ESP-IP>/`，点击 **中文**，确认打印机型号后先打印测试页。

### 手动刷机

从同一个固件目录选取下列四个文件。先核对 `SHA256SUMS`，再按 `manifest.json` 指定的地址写入。不要混用不同版本或不同配置的文件。

| 文件 | 写入地址 |
|---|---|
| `bootloader.bin` | `0x0000` |
| `partitions.bin` | `0x8000` |
| `ota_data_initial.bin` | `0xf000` |
| `firmware.bin` | `0x20000` |

也可以在项目根目录运行以下命令。请将示例串口和目录替换为实际值。

```bash
python -m pip install esptool pyserial
python tools/flash.py --port COM20 --build-dir firmware/hp/p1006
```

## 打印与扫描

- **iPhone、iPad 和 Mac**：在系统打印菜单中选择已发现的 AirPrint 打印机。
- **Windows IPP**：用 Microsoft IPP Class Driver 添加 `http://<ESP-IP>:631/ipp/print`。建议在路由器上为开发板保留固定 IP。
- **网页**：在主界面上传 PDF 或图片，选择纸张、页码和布局后打印。网页在浏览器中把文档转换为打印数据。直接通过 IPP 提交原始 PDF 与网页上传是两种不同的操作。
- **扫描**：选择支持扫描的 PIXMA 多功能机和 `pixma` 固件。能打印并不表示设备支持扫描。

### HP LaserJet M1005 在 Windows 下接收任务但不出纸

1. 确认使用 `hp` 固件，并在诊断日志中核对 USB ID `03f0:3b17`。若设备需要加载启动固件，请在 `/hp-firmware` 上传对应的 `sihpM1005.dl`，不要使用其他型号的文件。
2. 在 Windows 打印机属性中添加 **Standard TCP/IP Port**，地址填 ESP32 的局域网 IP，协议选 **RAW**，端口填 **9100**。使用 **HP LaserJet M1005 Class Driver**。测试直连时不要经过原有的电脑代理。
3. 先打印一页文字，再打印多页文档。在 `/diagnostics` 查看 `M1005 XQX` 记录中的修正页数和后续块数。若打印任务很小，后续块数为零也可能是正常现象。

仅当 XQX 页头同时指定纸盒值 4 和介质值 0 时，固件才改用自动供纸和普通纸。手动供纸任务若具有相同参数也会受到影响。第一页和后续每一页都保留首个 JBIG 块的 BIH，重复的 BIH 会改写为后续块标记。压缩图像数据和 PJL 原样传输。

### 2026 年 12 月 23 日加入的机型

- **爱普生 L3210**：使用 `standard`。USB ID `04b8:1188` 应匹配 `epson-l3210`，以 300 dpi 接收、360 dpi 单色 ESC/P Raster 输出。目前不支持彩色打印。
- **惠普 P2035**：使用 `hp` 或 `standard`。USB ID `03f0:5d17` 应匹配 `generic-pcl5-p2035`，支持 300 或 600 dpi，无需启动文件。打印机固件 `20081120` 只报告 ACL，仍需确认实际 PCL5 打印效果。固件 `20120105` 会报告 PCL。

## 管理与故障排查

| 页面 | 用途 |
|---|---|
| `/` | 查看状态、重命名、上传文件和打印 |
| `/setup` | 设置或更换 Wi-Fi |
| `/network` | 设置 DHCP 或静态 IP |
| `/update` | 检查 GitHub 版本、设置自动更新 |
| `/diagnostics` | 查看日志或下载诊断报告 |
| `/hp-firmware` | 为需要启动文件的 HP XQX 打印机上传对应文件 |

**按键**：空闲时短按 BOOT 可打印测试页，部分 PIXMA 多功能机会启动扫描。双击可打印测试页。任务执行时按住 2 秒可取消。按住 5 秒可打开配网页面。空闲时按住 10 秒可恢复 DHCP 并重启，已保存的 Wi-Fi 凭据会保留。

**指示灯**：黄色常亮表示等待设备，绿色常亮表示就绪，绿色闪烁表示正在打印。若红灯每闪五次停顿两秒，请重新连接打印机 USB 线或重启打印机。

日志中的 `completed` 表示 ESP32 已完成任务处理，不能证明纸张已输出。反馈问题时请附上固件版本、USB ID、所选驱动、打印方式、指示灯状态和脱敏后的日志。请勿公开 Wi-Fi 密码或私人文档。

## OTA 更新与源码编译

常规版通过 `/update` 检查对应目录中的 `version.json`。更新时请保持供电。开发工具 `tools/remote.py upload` 仅适用于开放 8080 端口的 `debug` 构建。若要测试版本号相同的自编译固件，请使用 USB 刷机。

准备 Python 3、Node.js 24 LTS 和 PlatformIO Core。在项目根目录运行以下命令，可将 `hp` 换为表中其他配置。

```bash
pio run -e hp
python tools/package_firmware.py --env hp
```

请勿提交 `.env`、`src/local_config.h` 或含有 Wi-Fi 凭据的固件。添加驱动请参阅[开发指南](../../../docs/ADD-PRINTER.md)。

## 许可与致谢

项目由 [Vũ Tuyển](https://github.com/marion001) 维护，采用 [GPL-3.0-or-later](LICENSE)，保留上游 [ngxson/esp32-usb-to-airprint](https://github.com/ngxson/esp32-usb-to-airprint) 的 [MIT 许可](LICENSE.upstream-MIT)。CAPT、JBIG、XQX、ZjStream 和 Brother 驱动的上游来源见 [英文说明](README.en.md)及各组件目录。项目独立开发，未经相关打印机厂商或 Apple 官方认证。
