# ESP32-S3智能万年历

基于ESP-IDF和LVGL的桌面万年历工程，配套Android应用及Python桌面工具。包含时间与农历显示、闹钟、温湿度、WiFi/BLE控制、烟雾检测和门磁模块。

本仓库针对ESP32-S3整理，保留原业务代码及本地依赖快照。当前默认关闭天气后台任务、麦克风和语音启动；具体以`main/main.c`中的`APP_ENABLE_*`为准。

## 目录

```text
.
├── main/                       固件入口与组件依赖
├── components/                 业务组件和第三方组件
│   ├── BSP、UI、clock          屏幕、触摸、界面与闹钟
│   ├── RTC、AHT20              实时时钟与温湿度
│   ├── WIFI、BLUETOOTH         联网与蓝牙
│   ├── APP_CONTROL             HTTP接口及控制命令
│   ├── SMOKE、SECURITY          烟雾与门磁
│   └── MICROPHONE、VOICE等      音频相关代码
├── managed_components/         已随仓库保存的本地覆盖依赖
├── esp32_calendar_android/     Android应用
├── pc_app/                     Python监控与BLE语音工具
├── docs/                       接线、依赖、上传及验证说明
├── sdkconfig.defaults          从原工程导出的完整默认配置
└── partitions-16MiB.csv         16MB Flash分区表
```

## 构建固件

- ESP-IDF：5.4.0，与原工程配置和现有构建记录一致。
- 芯片：ESP32-S3；Flash配置：16MB；PSRAM配置：Octal、80MHz。
- 中文字体、LVGL、ESP-SR模型及ESP32-S3预编译库随源码保留。ESP-IDF工具链需单独安装。

在已激活的ESP-IDF5.4终端中，进入仓库根目录：

```powershell
idf.py set-target esp32s3
idf.py build
idf.py -p COM11 flash monitor
```

将`COM11`替换为自己的串口。也可在PowerShell中显式加载本机安装的IDF：

```powershell
. .open_idf_terminal.ps1 -IdfPath "C:Espressiframeworksesp-idf-v5.4"
```

首次配置会根据`sdkconfig.defaults`和`sdkconfig.defaults.esp32s3`生成本机`sdkconfig`；生成文件已忽略。`dependencies.lock`由组件管理器重新生成，避免携带原电脑的绝对路径。

`main/idf_component.yml`使用`managed_components/`中的本地覆盖，其他组件也有相对路径依赖；因此该目录需要一并提交。第三方快照及裁剪范围见[依赖说明](docs/DEPENDENCIES.md)。

## 当前默认功能

| 功能 | 默认状态 | 配置位置 |
| --- | --- | --- |
| 屏幕、触摸、RTC、界面与闹钟 | 入口初始化 | `main/main.c` |
| AHT20、WiFi、BLE、DFPlayer | 启用 | `main/main.c` |
| 烟雾检测、门磁 | 启用 | `main/main.c` |
| 天气后台任务 | 关闭 | `APP_ENABLE_WEATHER=0` |
| 麦克风、语音启动 | 关闭 | `APP_ENABLE_MICROPHONE=0`、`APP_ENABLE_VOICE=0` |
| SoftAP热点 | 关闭，默认使用STA | `components/WIFI/app_wifi.h` |
| 固件ASSISTANT接口 | 保留框架，API地址与密钥为空 | `components/ASSISTANT/app_assistant.h` |

源码中存在语音采集并通过BLE传输的实现；保留ESP-SR依赖不代表默认启动离线语音识别。[接线与配置](docs/HARDWARE.md)列出当前引脚。

## 配套应用

- Android：用Android Studio打开`esp32_calendar_android/`，使用JDK17、Android SDK35。构建工具组合固定为AGP8.6.1与Gradle8.7，见[Android说明](esp32_calendar_android/README.md)。
- PC监控：在仓库根目录运行下面的命令，启动后将地址改为设备的实际IP；可用界面的Mock data查看原型。

```powershell
python -m pip install -r pc_app/requirements.txt
python pc_app/main.py
```

默认WiFi模式是STA。Android与PC工具中预填的`192.168.4.1`只有在设备确实使用该地址时才适用，连接同一网络后应填写设备的实际IP；BLE连接可独立使用。

## 上传GitHub

远程仓库为[Jij1ale/esp32](https://github.com/Jij1ale/esp32)，后续更新按[上传步骤](docs/UPLOAD.md)提交。源码树已排除编译缓存、固件备份、SDK安装包、恢复副本和本机Android路径；本机原Git目录未复制。

整理与检查记录见[验证说明](docs/VALIDATION.md)。本次整理未执行完整固件编译、Android APK构建或开发板验证。

## 许可证

项目业务代码尚未指定统一开源许可证。第三方组件保留各自许可证与版权信息，见[第三方说明](THIRD_PARTY_NOTICES.md)；中文字体的原始来源记录也在其中。
