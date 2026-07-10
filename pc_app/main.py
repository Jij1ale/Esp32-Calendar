from __future__ import annotations

import argparse
import json
import math
import random
import sys
import time
import urllib.error
import urllib.request
from dataclasses import dataclass
from datetime import datetime

from PySide6.QtCore import QObject, QRunnable, QSize, Qt, QThreadPool, QTimer, Signal, Slot
from PySide6.QtGui import QColor, QFont, QLinearGradient, QPainter, QPen
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QMainWindow,
    QPlainTextEdit,
    QPushButton,
    QSizePolicy,
    QVBoxLayout,
    QWidget,
)


DEFAULT_STATUS_URL = "http://192.168.4.1/api/status"


@dataclass
class SensorReading:
    temperature: float
    humidity: float
    source: str
    received_at: datetime


class FetchSignals(QObject):
    success = Signal(object)
    failure = Signal(str)


class StatusFetchTask(QRunnable):
    def __init__(self, url: str) -> None:
        super().__init__()
        self.url = url
        self.signals = FetchSignals()

    @Slot()
    def run(self) -> None:
        try:
            request = urllib.request.Request(self.url, headers={"Accept": "application/json"})
            with urllib.request.urlopen(request, timeout=3.0) as response:
                payload = response.read().decode("utf-8")
            data = json.loads(payload)
            temperature = pick_number(data, ("temperature_c", "temperature", "temp", "t"))
            humidity = pick_number(data, ("humidity_percent", "humidity", "hum", "h"))
            if temperature is None or humidity is None:
                sensor = data.get("sensor") if isinstance(data, dict) else None
                if isinstance(sensor, dict):
                    temperature = temperature if temperature is not None else pick_number(
                        sensor, ("temperature_c", "temperature", "temp", "t")
                    )
                    humidity = humidity if humidity is not None else pick_number(
                        sensor, ("humidity_percent", "humidity", "hum", "h")
                    )
            if temperature is None or humidity is None:
                raise ValueError("JSON did not contain temperature and humidity fields")
            self.signals.success.emit(
                SensorReading(
                    temperature=float(temperature),
                    humidity=float(humidity),
                    source="Device",
                    received_at=datetime.now(),
                )
            )
        except (urllib.error.URLError, TimeoutError, ValueError, json.JSONDecodeError) as exc:
            self.signals.failure.emit(str(exc))


def pick_number(data: object, keys: tuple[str, ...]) -> float | None:
    if not isinstance(data, dict):
        return None
    for key in keys:
        value = data.get(key)
        if isinstance(value, (int, float)):
            return float(value)
        if isinstance(value, str):
            try:
                return float(value)
            except ValueError:
                pass
    return None


class MetricGauge(QWidget):
    def __init__(self, title: str, unit: str, accent: str, min_value: float, max_value: float) -> None:
        super().__init__()
        self.title = title
        self.unit = unit
        self.accent = QColor(accent)
        self.min_value = min_value
        self.max_value = max_value
        self.value: float | None = None
        self.setMinimumSize(QSize(260, 210))
        self.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Expanding)

    def set_value(self, value: float | None) -> None:
        self.value = value
        self.update()

    def paintEvent(self, event) -> None:  # noqa: N802
        del event
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)

        rect = self.rect().adjusted(1, 1, -1, -1)
        painter.setPen(QPen(QColor("#263541"), 1))
        painter.setBrush(QColor("#141b22"))
        painter.drawRoundedRect(rect, 8, 8)

        gradient = QLinearGradient(0, 0, self.width(), self.height())
        gradient.setColorAt(0, QColor(255, 255, 255, 16))
        gradient.setColorAt(1, QColor(self.accent.red(), self.accent.green(), self.accent.blue(), 30))
        painter.setPen(Qt.PenStyle.NoPen)
        painter.setBrush(gradient)
        painter.drawRoundedRect(rect.adjusted(1, 1, -1, -1), 8, 8)

        painter.setPen(QColor("#93a4b3"))
        title_font = QFont("Microsoft YaHei UI", 12, QFont.Weight.DemiBold)
        painter.setFont(title_font)
        painter.drawText(rect.adjusted(24, 22, -24, -22), Qt.AlignmentFlag.AlignLeft, self.title)

        center_x = rect.center().x()
        center_y = rect.top() + 130
        radius = min(rect.width(), rect.height()) * 0.32
        arc_rect = (
            int(center_x - radius),
            int(center_y - radius),
            int(radius * 2),
            int(radius * 2),
        )

        painter.setPen(QPen(QColor("#26323d"), 12, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
        painter.drawArc(*arc_rect, 210 * 16, -240 * 16)

        progress = 0.0
        if self.value is not None:
            progress = max(0.0, min(1.0, (self.value - self.min_value) / (self.max_value - self.min_value)))

        painter.setPen(QPen(self.accent, 12, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
        painter.drawArc(*arc_rect, 210 * 16, int(-240 * progress * 16))

        if self.value is None:
            value_text = "--"
        elif self.unit == "%":
            value_text = f"{self.value:.0f}"
        else:
            value_text = f"{self.value:.1f}"

        painter.setPen(QColor("#f4f8fb"))
        value_font = QFont("Segoe UI", 36, QFont.Weight.Bold)
        painter.setFont(value_font)
        painter.drawText(rect.adjusted(16, 70, -16, -40), Qt.AlignmentFlag.AlignCenter, value_text)

        painter.setPen(QColor("#93a4b3"))
        unit_font = QFont("Segoe UI", 14, QFont.Weight.Medium)
        painter.setFont(unit_font)
        painter.drawText(rect.adjusted(16, 138, -16, -26), Qt.AlignmentFlag.AlignCenter, self.unit)


class StatusBadge(QLabel):
    def __init__(self) -> None:
        super().__init__("Disconnected")
        self.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.setFixedHeight(28)
        self.set_connected(False)

    def set_connected(self, connected: bool, text: str | None = None) -> None:
        self.setText(text or ("Connected" if connected else "Disconnected"))
        if connected:
            self.setProperty("state", "ok")
        else:
            self.setProperty("state", "bad")
        self.style().unpolish(self)
        self.style().polish(self)


class MainWindow(QMainWindow):
    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("ESP32-S3 Environment Console")
        self.resize(1040, 680)
        self.thread_pool = QThreadPool.globalInstance()
        self.refresh_in_progress = False
        self.mock_started_at = time.time()

        self.temperature_gauge = MetricGauge("Temperature", "deg C", "#20c997", -10.0, 50.0)
        self.humidity_gauge = MetricGauge("Humidity", "% RH", "#ffb020", 0.0, 100.0)
        self.status_badge = StatusBadge()
        self.url_edit = QLineEdit(DEFAULT_STATUS_URL)
        self.refresh_button = QPushButton("Refresh")
        self.auto_refresh = QCheckBox("Auto refresh")
        self.mock_mode = QCheckBox("Mock data")
        self.last_update_label = QLabel("--")
        self.source_label = QLabel("--")
        self.log_view = QPlainTextEdit()
        self.timer = QTimer(self)

        self.build_ui()
        self.apply_style()
        self.connect_signals()
        self.update_with_mock("Ready")

    def build_ui(self) -> None:
        central = QWidget()
        root = QVBoxLayout(central)
        root.setContentsMargins(28, 24, 28, 24)
        root.setSpacing(18)

        header = QHBoxLayout()
        title_box = QVBoxLayout()
        title = QLabel("ESP32-S3 Environment Console")
        title.setObjectName("Title")
        subtitle = QLabel("Temperature and humidity monitor")
        subtitle.setObjectName("Subtitle")
        title_box.addWidget(title)
        title_box.addWidget(subtitle)
        header.addLayout(title_box, 1)
        header.addWidget(self.status_badge)
        root.addLayout(header)

        control_frame = QFrame()
        control_frame.setObjectName("Panel")
        control = QGridLayout(control_frame)
        control.setContentsMargins(18, 16, 18, 16)
        control.setHorizontalSpacing(12)
        control.setVerticalSpacing(10)

        url_label = QLabel("Status URL")
        url_label.setObjectName("FieldLabel")
        control.addWidget(url_label, 0, 0)
        control.addWidget(self.url_edit, 0, 1)
        control.addWidget(self.refresh_button, 0, 2)
        control.addWidget(self.auto_refresh, 1, 1)
        control.addWidget(self.mock_mode, 1, 2)
        root.addWidget(control_frame)

        metrics = QHBoxLayout()
        metrics.setSpacing(18)
        metrics.addWidget(self.temperature_gauge)
        metrics.addWidget(self.humidity_gauge)
        root.addLayout(metrics, 1)

        info_frame = QFrame()
        info_frame.setObjectName("Panel")
        info = QGridLayout(info_frame)
        info.setContentsMargins(18, 14, 18, 14)
        info.setHorizontalSpacing(20)
        info.setVerticalSpacing(8)
        info.addWidget(self.make_info_label("Source"), 0, 0)
        info.addWidget(self.source_label, 0, 1)
        info.addWidget(self.make_info_label("Last update"), 0, 2)
        info.addWidget(self.last_update_label, 0, 3)
        root.addWidget(info_frame)

        log_title = QLabel("Communication Log")
        log_title.setObjectName("SectionTitle")
        root.addWidget(log_title)
        self.log_view.setReadOnly(True)
        self.log_view.setMaximumBlockCount(200)
        self.log_view.setFixedHeight(120)
        root.addWidget(self.log_view)

        self.setCentralWidget(central)

    def make_info_label(self, text: str) -> QLabel:
        label = QLabel(text)
        label.setObjectName("FieldLabel")
        return label

    def connect_signals(self) -> None:
        self.refresh_button.clicked.connect(self.refresh_status)
        self.auto_refresh.toggled.connect(self.on_auto_refresh_changed)
        self.mock_mode.toggled.connect(self.on_mock_mode_changed)
        self.timer.timeout.connect(self.refresh_status)

    def apply_style(self) -> None:
        self.setStyleSheet(
            """
            QWidget {
                background: #0d1116;
                color: #e8eef3;
                font-family: "Microsoft YaHei UI", "Segoe UI";
                font-size: 14px;
            }
            #Title {
                font-size: 26px;
                font-weight: 700;
                color: #f7fafc;
            }
            #Subtitle {
                color: #8fa1b2;
                font-size: 13px;
            }
            #SectionTitle {
                color: #c7d2dc;
                font-size: 15px;
                font-weight: 600;
            }
            #Panel {
                background: #121922;
                border: 1px solid #24313d;
                border-radius: 8px;
            }
            #FieldLabel {
                color: #7f92a3;
                font-size: 12px;
                font-weight: 600;
            }
            QLineEdit {
                background: #0c1218;
                border: 1px solid #2b3a46;
                border-radius: 6px;
                padding: 8px 10px;
                selection-background-color: #20c997;
            }
            QLineEdit:focus {
                border-color: #20c997;
            }
            QPushButton {
                background: #1f8f78;
                color: white;
                border: 0;
                border-radius: 6px;
                padding: 9px 18px;
                font-weight: 700;
            }
            QPushButton:hover {
                background: #25a88d;
            }
            QPushButton:disabled {
                background: #33414d;
                color: #8494a3;
            }
            QCheckBox {
                color: #aab8c4;
                spacing: 8px;
            }
            QCheckBox::indicator {
                width: 16px;
                height: 16px;
                border-radius: 4px;
                border: 1px solid #3a4b59;
                background: #0c1218;
            }
            QCheckBox::indicator:checked {
                background: #20c997;
                border-color: #20c997;
            }
            QPlainTextEdit {
                background: #0b1015;
                border: 1px solid #24313d;
                border-radius: 8px;
                color: #b7c5d0;
                padding: 10px;
                font-family: Consolas, "Cascadia Mono";
                font-size: 12px;
            }
            QLabel[state="ok"] {
                background: rgba(32, 201, 151, 0.14);
                border: 1px solid #20c997;
                border-radius: 14px;
                color: #7ff0cf;
                padding: 0 14px;
                font-weight: 700;
            }
            QLabel[state="bad"] {
                background: rgba(255, 176, 32, 0.12);
                border: 1px solid #ffb020;
                border-radius: 14px;
                color: #ffd28a;
                padding: 0 14px;
                font-weight: 700;
            }
            """
        )

    @Slot()
    def refresh_status(self) -> None:
        if self.refresh_in_progress:
            return
        if self.mock_mode.isChecked():
            self.update_with_mock("Mock refresh")
            return

        self.refresh_in_progress = True
        self.refresh_button.setEnabled(False)
        url = self.url_edit.text().strip()
        self.append_log(f"GET {url}")
        task = StatusFetchTask(url)
        task.signals.success.connect(self.on_fetch_success)
        task.signals.failure.connect(self.on_fetch_failure)
        self.thread_pool.start(task)

    @Slot(object)
    def on_fetch_success(self, reading: SensorReading) -> None:
        self.refresh_in_progress = False
        self.refresh_button.setEnabled(True)
        self.apply_reading(reading)
        self.status_badge.set_connected(True)
        self.append_log(
            f"OK temperature={reading.temperature:.1f} deg C humidity={reading.humidity:.0f}%"
        )

    @Slot(str)
    def on_fetch_failure(self, message: str) -> None:
        self.refresh_in_progress = False
        self.refresh_button.setEnabled(True)
        self.status_badge.set_connected(False, "Offline")
        self.append_log(f"ERROR {message}")

    def update_with_mock(self, reason: str) -> None:
        elapsed = time.time() - self.mock_started_at
        temperature = 26.4 + math.sin(elapsed / 9.0) * 1.8 + random.uniform(-0.12, 0.12)
        humidity = 58.0 + math.cos(elapsed / 11.0) * 6.0 + random.uniform(-0.5, 0.5)
        self.apply_reading(
            SensorReading(
                temperature=temperature,
                humidity=humidity,
                source="Mock",
                received_at=datetime.now(),
            )
        )
        self.status_badge.set_connected(True, "Preview")
        self.append_log(f"{reason}: temperature={temperature:.1f} deg C humidity={humidity:.0f}%")

    def apply_reading(self, reading: SensorReading) -> None:
        self.temperature_gauge.set_value(reading.temperature)
        self.humidity_gauge.set_value(reading.humidity)
        self.source_label.setText(reading.source)
        self.last_update_label.setText(reading.received_at.strftime("%H:%M:%S"))

    @Slot(bool)
    def on_auto_refresh_changed(self, enabled: bool) -> None:
        if enabled:
            self.timer.start(3000)
            self.append_log("Auto refresh enabled, interval=3s")
            self.refresh_status()
        else:
            self.timer.stop()
            self.append_log("Auto refresh disabled")

    @Slot(bool)
    def on_mock_mode_changed(self, enabled: bool) -> None:
        if enabled:
            self.append_log("Mock data enabled")
            self.update_with_mock("Preview")
        else:
            self.append_log("Mock data disabled")

    def append_log(self, text: str) -> None:
        timestamp = datetime.now().strftime("%H:%M:%S")
        self.log_view.appendPlainText(f"[{timestamp}] {text}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--screenshot", help="Save a preview screenshot and exit.")
    args = parser.parse_args()

    app = QApplication(sys.argv)
    window = MainWindow()
    window.show()

    if args.screenshot:
        window.mock_mode.setChecked(True)

        def save_preview() -> None:
            pixmap = window.grab()
            pixmap.save(args.screenshot)
            app.quit()

        QTimer.singleShot(400, save_preview)

    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
