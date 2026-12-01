# ESP32万年历Android应用

原生Android项目，支持通过WiFi HTTP接口或BLE读取设备状态、同步时间、设置闹钟及其他控制。语音与AI相关交互以当前Java实现为准。

## 构建

用Android Studio打开当前`esp32_calendar_android/`目录。使用JDK17，安装Android SDK35。整理后的组合为AGP8.6.1、Gradle8.7；依据见[依赖说明](../docs/DEPENDENCIES.md)。

```powershell
Copy-Item local.properties.example local.properties
# 编辑local.properties，填入自己的Android SDK目录。
.gradlew.bat assembleDebug
```

Android Studio也会创建本机`local.properties`。它与构建输出、IDE缓存均已忽略。首次构建需要网络下载Gradle与插件；本次整理未完成APK构建。

## 连接

- WiFi：ESP32当前默认使用STA模式。让手机与设备处于同一网络，在应用中填写设备实际地址。预填的`http://192.168.4.1`仅适用于设备确实使用该地址的情况。
- BLE：扫描`ESP32S3-Hardware`。服务`0x00FF`；状态`0xFF01`、命令`0xFF02`、语音`0xFF03`。
- DeepSeek API Key由应用界面输入；源码没有预填个人密钥。

HTTP路由及硬件配置见[硬件与接口说明](../docs/HARDWARE.md)。
