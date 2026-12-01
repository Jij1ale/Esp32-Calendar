# 接线与本机配置

以下根据当前源码宏记录引脚。它们是代码配置，不能替代实际接线检查。

| 模块 | 信号与ESP32-S3 GPIO | 定义文件 |
| --- | --- | --- |
| ILI9341屏幕 | CS=4、RST=5、DC=6、MOSI=7、SCLK=15、LED=16、MISO=17 | `components/BSP/LCD/lcd.c` |
| FT6336U触摸 | SCL=18、RST=8、SDA=19、INT=20，I2C地址0x38 | `components/BSP/LCD/lcd.c` |
| 屏幕SD卡 | CS=9 | `components/BSP/LCD/lcd.c` |
| DS3231 | SDA=12、SCL=11、INT=13 | `components/RTC/rtc_ds3231.h` |
| AHT20 | SDA=2、SCL=1 | `components/AHT20/aht20.h` |
| DFPlayer | TX=40、RX=39、BUSY=38 | `components/DFPLAYER/dfplayer.h` |
| 烟雾传感器 | AO=10，ADC_CHANNEL_9 | `components/SMOKE/app_smoke.h` |
| 霍尔/门磁 | GPIO48 | `components/SECURITY/app_security.h` |
| ICS-43434 | BCLK=21、WS=14、DIN=47，默认左声道、16kHz | `components/MICROPHONE/app_microphone.h` |

## 配置入口

- 功能开关：`main/main.c`的`APP_ENABLE_*`。整理时保留原值。
- WiFi：默认STA模式，可在屏幕界面输入网络信息。源码没有预置个人WiFi账号；连接信息由设备运行时保存。
- 可选SoftAP：`components/WIFI/app_wifi.h`。保留原示例密码`12345678`，默认关闭。
- 门磁演示PIN：`components/SECURITY/app_security.h`，保留原示例值`1234`。
- 固件ASSISTANT：`components/ASSISTANT/app_assistant.h`中的URL和API_KEY默认为空。
- Android的DeepSeek API Key通过应用界面输入，源码保留该配置流程。
- Android SDK路径：复制`esp32_calendar_android/local.properties.example`为`local.properties`后修改；实际文件已忽略。
- 编译选项：执行`idf.py menuconfig`。若希望把后续配置分享给其他人，更新版本化的`sdkconfig.defaults`并检查差异。

## 接口位置

HTTP路由实现在`components/APP_CONTROL/app_control.c`：

| 方法 | 路径 |
| --- | --- |
| GET | `/api/status`、`/api/security`、`/api/smoke`、`/api/weather`、`/api/events` |
| POST | `/api/time`、`/api/alarm`、`/api/security`、`/api/smoke`、`/api/wifi`、`/api/events`、`/api/command` |
| OPTIONS | `/api/*` |

BLE服务UUID为`0x00FF`；状态、命令、语音特征分别为`0xFF01`、`0xFF02`、`0xFF03`。具体格式以`components/BLUETOOTH/app_bluetooth.c`及配套客户端为准。
