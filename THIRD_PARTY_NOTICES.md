# 第三方代码与资源

本文件记录整理时能从本地文件确认的来源。业务代码未新增统一开源许可证；第三方文件中的版权、SPDX和许可证声明均随源文件保留。

| 内容 | 本地声明与来源 |
| --- | --- |
| LVGL | `components/lvgl/LICENCE.txt`、`COPYRIGHTS.md`及`src/libs/`下各自许可证；上游：https://github.com/lvgl/lvgl |
| ESP-SR | `components/esp-sr/LICENSE`；该许可证含仅限Espressif产品使用的条件；上游：https://github.com/espressif/esp-sr |
| esp_lvgl_port | `components/esp_lvgl_port/license.txt`及清单中的esp-bsp来源记录 |
| ILI9341驱动 | `components/esp_lcd_ili9341/license.txt`及清单中的esp-bsp来源记录 |
| cmake_utilities | `components/cmake_utilities/license.txt`及清单中的esp-iot-solution来源记录 |
| cJSON | `managed_components/espressif__cjson/cJSON.h`、`cJSON.c`开头的MIT版权声明 |
| dl_fft | `managed_components/espressif__dl_fft/`源文件中的Espressif版权及Apache-2.0 SPDX；通用许可证全文见`third_party/licenses/Apache-2.0.txt` |
| ESP-DSP | `managed_components/espressif__esp-dsp/LICENSE`及各源文件声明 |
| Gradle Wrapper | `esp32_calendar_android/gradlew`和`gradlew.bat`保留Gradle版权与Apache-2.0声明 |

## 项目中文字体

`components/BSP/LCD/fonts.c`生成说明记录原字体文件名为`QiheiLenovo-60S.a1a7099a.ttf`。本地工程未附该字体的独立授权文件。整理版保留现有字库以维持显示内容，未替它声明开源许可；公开分发该资源时需确认原字体允许的用途，或另行替换为授权明确的字体。
