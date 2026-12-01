# ESP32-S3 PC工具

`main.py`是基于PySide6的设备状态查看原型；`voice_ble_client.py`负责BLE音频接收和PC端识别辅助。

在仓库根目录运行：

```powershell
python -m pip install -r pc_app/requirements.txt
python pc_app/main.py
```

可通过界面的Mock data查看原型。连接设备时，将状态接口改为`http://设备实际IP/api/status`。固件默认STA模式，界面预填的`192.168.4.1`需要按实际连接调整。

BLE语音工具：

```powershell
python pc_app/voice_ble_client.py
```

该工具需要固件启用相应语音链路、电脑蓝牙以及`bleak`、`faster-whisper`依赖。识别模型首次使用可能需要下载；源码保留原流程。录音输出目录已加入忽略规则。

本次仅进行Python语法检查，未验证设备连接或语音识别效果。
