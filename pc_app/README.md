# ESP32-S3 PC Monitor

PySide6 prototype for viewing temperature and humidity from the ESP32-S3 device.

## Run

```powershell
E:\anaconda3\python.exe .\pc_app\main.py
```

The default status endpoint is:

```text
http://192.168.4.1/api/status
```

Expected JSON can be any of these simple forms:

```json
{
  "temperature_c": 26.5,
  "humidity_percent": 58
}
```

or:

```json
{
  "sensor": {
    "temperature": 26.5,
    "humidity": 58
  }
}
```

Use `Mock data` to preview the interface before the ESP32 HTTP API is ready.
