# 依赖快照

这份仓库保留原工程中实际使用的本地文件，避免把本地修改或开发版依赖替换为其他版本。未携带ESP-IDF安装目录。

| 目录 | 本地版本记录 | 保留范围 |
| --- | --- | --- |
| `components/lvgl` | 9.6.0-dev，来自`include/lvgl/lv_version.h` | 源码、公共头、配置、CMake支持、库、演示与示例；排除上游测试、文档、字体生成工具和其他平台打包资料 |
| `components/esp-sr` | 2.4.6 | 源码、全部模型选择数据、ESP32-S3头文件/静态库、TTS数据与ESP32-S3静态库；排除其他芯片静态库及上游测试/文档 |
| `components/esp_lvgl_port` | 2.8.0~1 | 本地源码与许可证 |
| `components/esp_lcd_ili9341` | 2.0.2 | 本地源码与许可证 |
| `components/cmake_utilities` | 0.5.3 | 本地构建工具与许可证 |
| `managed_components/espressif__cjson` | 1.7.19 | 原本地覆盖文件，版权声明位于头文件/源文件 |
| `managed_components/espressif__dl_fft` | 0.6.0 | 原本地覆盖文件，源文件保留SPDX声明 |
| `managed_components/espressif__esp-dsp` | 主清单声明1.8.0；本地组件清单未标版本 | 保留实际本地快照，不把版本声明当作上游文件一致性证明 |

## 为什么提交managed_components

`main/idf_component.yml`显式将三个依赖覆盖到相邻的`managed_components/`目录。它们在这个项目中属于随仓库交付的本地快照，不能按普通下载缓存整体删除或忽略。

依赖中保留原有相对路径覆盖。原`dependencies.lock`含本机绝对路径，因此未提交；组件管理器会在新环境中重新生成。

## 目标范围

这份整理版针对ESP32-S3。ESP-SR仅保留该芯片的头文件和预编译库；若改用其他芯片，需补齐对应目标的原版库后重新配置。所有文件继续按各自许可证使用，见根目录`THIRD_PARTY_NOTICES.md`。

## Android工具

原工程使用AGP8.5.2、Gradle9.3.0和compileSdk35。整理版将工具组合改为AGP8.6.1、Gradle8.7、JDK17，Java与资源业务文件保持原样。该版本组合及API35支持范围依据[Android官方AGP8.6说明](https://developer.android.com/build/releases/agp-8-6-0-release-notes)。

首次构建Android应用仍需下载Gradle、Android插件及SDK依赖。Python依赖保留在`pc_app/requirements.txt`。
