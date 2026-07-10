# ESP32 万年历 Android App

原生 Android 项目，仅面向 Android。

## 功能

- WiFi 连接 ESP32 SoftAP 后，通过 `http://192.168.4.1` 读取状态。
- 显示温度、湿度、设备时间、闹钟状态。
- 一键同步手机时间到 DS3231。
- 设置闹钟时间和启用状态。
- BLE 扫描 `ESP32S3-Hardware`，读取 `0xFF01` 状态特征，写入 `0xFF02` 命令特征。

## 打开方式

用 Android Studio 打开本目录：

```text
E:\ESP32\apps\esp32_calendar_android
```

首次打开需要 Android Studio 同步 Gradle。

## 设备端协议

WiFi:

```text
GET  /api/status
POST /api/time
POST /api/alarm
```

BLE:

```text
Service: 0x00FF
Status:  0xFF01 read
Command: 0xFF02 write
```
