"""RIGOL DS1000Z-E USB 示波器抓图和阈值监控工具。

本工具面向 NTP012 mini DCDC 调试：
1. 一键保存当前示波器截图。
2. 一键保存 CH1/CH2 屏幕波形 CSV 和测量摘要。
3. 低速轮询最大/最小电压，超过阈值后自动保存证据。
4. 设置示波器单次触发，让示波器硬件等待过压/掉压瞬间。
"""

from __future__ import annotations

import csv
import datetime as dt
import math
import os
import queue
import re
import threading
import time
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

import pyvisa


DEFAULT_RESOURCE = "USB0::0x1AB1::0x0517::DS1ZE243207573::INSTR"
DEFAULT_SAVE_DIR = Path(r"E:\NTP012_mini\scope_logs")
DEFAULT_CHANNELS = ("CHAN1", "CHAN2")
CHANNEL_SIGNAL_NAMES = {
    "CHAN1": "SW节点",
    "CHAN2": "输入电压",
}
CHANNEL_FILE_NAMES = {
    "CHAN1": "SW_node",
    "CHAN2": "input_voltage",
}
CH1_SWITCH_MEASUREMENTS = {
    "frequency_hz": ":MEASure:FREQuency?",
    "period_s": ":MEASure:PERiod?",
    "positive_width_s": ":MEASure:PWIDth?",
    "negative_width_s": ":MEASure:NWIDth?",
    "positive_duty_percent": ":MEASure:PDUTy?",
    "negative_duty_percent": ":MEASure:NDUTy?",
}
DEFAULT_TIMEOUT_MS = 3000
MONITOR_QUERY_TIMEOUT_MS = 1000
DEFAULT_CHUNK_SIZE = 1024 * 1024
MONITOR_INVALID_HINT_COUNT = 3
ARM_POLL_INTERVAL_S = 0.5
ARM_DEFAULT_TIMEOUT_S = 120.0


class RigolScopeClient:
    """RIGOL 示波器 SCPI 客户端，封装截图、波形和测量值读取。"""

    def __init__(self) -> None:
        self.resource_manager: pyvisa.ResourceManager | None = None
        self.instrument = None
        self.resource_name = ""

    def list_resources(self) -> tuple[str, ...]:
        """返回当前 VISA 能识别到的仪器资源列表。"""
        resource_manager = pyvisa.ResourceManager()
        try:
            return tuple(resource_manager.list_resources())
        finally:
            resource_manager.close()

    def connect(self, resource_name: str) -> str:
        """连接示波器并返回 *IDN? 查询结果。"""
        self.close()
        self.resource_manager = pyvisa.ResourceManager()
        self.instrument = self.resource_manager.open_resource(resource_name)
        self.instrument.timeout = DEFAULT_TIMEOUT_MS
        self.instrument.chunk_size = DEFAULT_CHUNK_SIZE
        self.resource_name = resource_name
        return self.query("*IDN?").strip()

    def close(self) -> None:
        """关闭当前 VISA 连接，释放 USB 仪器句柄。"""
        if self.instrument is not None:
            self.instrument.close()
            self.instrument = None
        if self.resource_manager is not None:
            self.resource_manager.close()
        self.resource_manager = None
        self.resource_name = ""

    def force_close(self) -> None:
        """强制关闭当前连接，用于中断正在阻塞的 VISA 读取。"""
        try:
            if self.instrument is not None:
                self.instrument.close()
        finally:
            self.instrument = None
            if self.resource_manager is not None:
                self.resource_manager.close()
                self.resource_manager = None
            self.resource_name = ""

    def require_instrument(self):
        """返回当前仪器句柄；未连接时抛出异常，避免静默失败。"""
        if self.instrument is None:
            raise RuntimeError("示波器未连接")
        return self.instrument

    def write(self, command: str) -> None:
        """发送一条不带返回值的 SCPI 命令。"""
        self.require_instrument().write(command)

    def query(self, command: str) -> str:
        """发送一条带返回值的 SCPI 命令。"""
        return self.require_instrument().query(command)

    def query_ieee_block(self, command: str) -> bytes:
        """读取 IEEE 二进制块数据，用于截图和波形数据。"""
        instrument = self.require_instrument()
        instrument.write(command)
        raw = instrument.read_raw()

        if not raw.startswith(b"#"):
            return raw.strip()

        header_digits = int(raw[1:2].decode("ascii"))
        length_start = 2
        length_end = length_start + header_digits
        payload_length = int(raw[length_start:length_end].decode("ascii"))
        payload_start = length_end
        payload_end = payload_start + payload_length
        return raw[payload_start:payload_end]

    def capture_screen_png(self, output_path: Path) -> None:
        """保存当前示波器屏幕截图为 PNG 文件。"""
        image_bytes = self.query_ieee_block(":DISP:DATA? ON,OFF,PNG")
        output_path.write_bytes(image_bytes)

    def read_measurements(self, channel: str) -> dict[str, float]:
        """读取指定通道的最大值、最小值和峰峰值。"""
        instrument = self.require_instrument()
        old_timeout = instrument.timeout
        try:
            instrument.timeout = MONITOR_QUERY_TIMEOUT_MS
            measurements = {
                "vmax": self.normalize_measurement(float(self.query(f":MEASure:VMAX? {channel}"))),
                "vmin": self.normalize_measurement(float(self.query(f":MEASure:VMIN? {channel}"))),
                "vpp": self.normalize_measurement(float(self.query(f":MEASure:VPP? {channel}"))),
            }

            if channel == "CHAN1":
                measurements.update(self.read_switch_measurements(channel))

            return measurements
        finally:
            if self.instrument is not None:
                instrument.timeout = old_timeout

    def read_switch_measurements(self, channel: str) -> dict[str, float]:
        """读取 SW 节点专用测量值：频率、周期、脉宽和占空比。"""
        measurements: dict[str, float] = {}

        for name, command in CH1_SWITCH_MEASUREMENTS.items():
            try:
                measurements[name] = self.normalize_measurement(float(self.query(f"{command} {channel}")))
            except Exception:
                measurements[name] = math.nan

        return measurements

    @staticmethod
    def normalize_measurement(value: float) -> float:
        """把示波器未测到数据时返回的超大占位值转成 NaN。"""
        if abs(value) > 1.0e30:
            return math.nan
        return value

    def read_waveform_ascii(self, channel: str) -> tuple[list[float], list[float]]:
        """读取指定通道屏幕波形，返回时间序列和电压序列。"""
        self.write(f":WAV:SOUR {channel}")
        self.write(":WAV:MODE NORM")
        self.write(":WAV:FORM ASC")
        preamble = self.query(":WAV:PRE?").strip()
        payload = self.query_ieee_block(":WAV:DATA?")

        parts = preamble.split(",")
        point_count = int(float(parts[2]))
        x_increment = float(parts[4])
        x_origin = float(parts[5])
        x_reference = float(parts[6])

        voltage_text = payload.decode("ascii", errors="ignore").strip()
        voltages = [float(item) for item in voltage_text.split(",") if item]
        times = [
            x_origin + ((index - x_reference) * x_increment)
            for index in range(min(point_count, len(voltages)))
        ]

        return times, voltages[: len(times)]

    def setup_single_trigger(self, channel: str, level_v: float, slope: str) -> None:
        """设置边沿单次触发，交给示波器硬件等待过压或掉压事件。"""
        self.write(":TRIGger:MODE EDGE")
        self.write(f":TRIGger:EDGE:SOURce {channel}")
        self.write(f":TRIGger:EDGE:SLOPe {slope}")
        self.write(f":TRIGger:EDGE:LEVel {level_v}")
        self.write(":SINGle")

    def query_trigger_status(self) -> str:
        """读取触发状态，用于判断单次触发是否已经捕捉完成。"""
        return self.query(":TRIGger:STATus?").strip().upper()


class ScopeToolApp:
    """Tkinter 图形界面，提供一键抓证据和低速阈值监控。"""

    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title("NTP012 RIGOL 示波器抓证据工具")
        self.root.geometry("980x680")

        self.scope = RigolScopeClient()
        self.monitor_thread: threading.Thread | None = None
        self.monitor_stop = threading.Event()
        self.scope_lock = threading.Lock()
        self.log_queue: queue.Queue[str] = queue.Queue()
        self.monitor_samples: list[dict[str, float | str]] = []
        self.monitor_session_dir: Path | None = None
        self.monitor_session_prefix = ""

        self.resource_var = tk.StringVar(value=DEFAULT_RESOURCE)
        self.save_dir_var = tk.StringVar(value=str(DEFAULT_SAVE_DIR))
        self.monitor_channel_var = tk.StringVar(value="CHAN1")
        self.trigger_channel_var = tk.StringVar(value="CHAN1")
        self.trigger_slope_var = tk.StringVar(value="POS")
        self.arm_timeout_var = tk.StringVar(value="120")
        self.high_threshold_var = tk.StringVar(value="58.0")
        self.low_threshold_var = tk.StringVar(value="")
        self.monitor_interval_var = tk.StringVar(value="1.0")
        self.trigger_level_var = tk.StringVar(value="58.0")
        self.stop_after_capture_var = tk.BooleanVar(value=True)
        self.capture_waveforms_var = tk.BooleanVar(value=True)

        self.resource_combo: ttk.Combobox | None = None
        self.monitor_button: ttk.Button | None = None

        self.build_ui()
        self.refresh_resources()
        self.root.after(100, self.flush_log_queue)

    def build_ui(self) -> None:
        """创建主界面控件。"""
        main = ttk.Frame(self.root, padding=12)
        main.pack(fill=tk.BOTH, expand=True)

        connection = ttk.LabelFrame(main, text="连接")
        connection.pack(fill=tk.X)

        ttk.Label(connection, text="VISA资源").grid(row=0, column=0, sticky=tk.W, padx=6, pady=6)
        self.resource_combo = ttk.Combobox(connection, textvariable=self.resource_var, width=58)
        self.resource_combo.grid(row=0, column=1, sticky=tk.EW, padx=6, pady=6)
        ttk.Button(connection, text="刷新", command=self.refresh_resources).grid(row=0, column=2, padx=6, pady=6)
        ttk.Button(connection, text="连接", command=self.connect_scope).grid(row=0, column=3, padx=6, pady=6)
        connection.columnconfigure(1, weight=1)

        output = ttk.LabelFrame(main, text="保存")
        output.pack(fill=tk.X, pady=(10, 0))

        ttk.Label(output, text="保存目录").grid(row=0, column=0, sticky=tk.W, padx=6, pady=6)
        ttk.Entry(output, textvariable=self.save_dir_var).grid(row=0, column=1, sticky=tk.EW, padx=6, pady=6)
        ttk.Button(output, text="选择目录", command=self.choose_save_dir).grid(row=0, column=2, padx=6, pady=6)
        output.columnconfigure(1, weight=1)

        capture = ttk.LabelFrame(main, text="手动抓取")
        capture.pack(fill=tk.X, pady=(10, 0))

        ttk.Button(capture, text="一键截图 + 波形 + 摘要", command=self.capture_once_async).grid(row=0, column=0, padx=6, pady=8)
        ttk.Checkbutton(capture, text="同时保存 CH1/CH2 波形 CSV", variable=self.capture_waveforms_var).grid(row=0, column=1, padx=6, pady=8)
        ttk.Label(capture, text="固定信号：CH1=SW节点，CH2=输入电压").grid(row=0, column=2, sticky=tk.W, padx=12, pady=8)

        monitor = ttk.LabelFrame(main, text="低速阈值监控")
        monitor.pack(fill=tk.X, pady=(10, 0))

        ttk.Label(monitor, text="通道").grid(row=0, column=0, sticky=tk.W, padx=6, pady=6)
        ttk.Combobox(monitor, textvariable=self.monitor_channel_var, values=DEFAULT_CHANNELS, width=8).grid(row=0, column=1, padx=6, pady=6)
        ttk.Label(monitor, text="高阈值(V)").grid(row=0, column=2, sticky=tk.W, padx=6, pady=6)
        ttk.Entry(monitor, textvariable=self.high_threshold_var, width=10).grid(row=0, column=3, padx=6, pady=6)
        ttk.Label(monitor, text="低阈值(V)").grid(row=0, column=4, sticky=tk.W, padx=6, pady=6)
        ttk.Entry(monitor, textvariable=self.low_threshold_var, width=10).grid(row=0, column=5, padx=6, pady=6)
        ttk.Label(monitor, text="间隔(s)").grid(row=0, column=6, sticky=tk.W, padx=6, pady=6)
        ttk.Entry(monitor, textvariable=self.monitor_interval_var, width=10).grid(row=0, column=7, padx=6, pady=6)
        ttk.Checkbutton(monitor, text="触发后停止", variable=self.stop_after_capture_var).grid(row=0, column=8, padx=6, pady=6)
        self.monitor_button = ttk.Button(monitor, text="开始监控", command=self.toggle_monitor)
        self.monitor_button.grid(row=0, column=9, padx=6, pady=6)

        trigger = ttk.LabelFrame(main, text="示波器单次触发")
        trigger.pack(fill=tk.X, pady=(10, 0))

        ttk.Label(trigger, text="通道").grid(row=0, column=0, sticky=tk.W, padx=6, pady=6)
        ttk.Combobox(trigger, textvariable=self.trigger_channel_var, values=DEFAULT_CHANNELS, width=8).grid(row=0, column=1, padx=6, pady=6)
        ttk.Label(trigger, text="触发电平(V)").grid(row=0, column=2, sticky=tk.W, padx=6, pady=6)
        ttk.Entry(trigger, textvariable=self.trigger_level_var, width=10).grid(row=0, column=3, padx=6, pady=6)
        ttk.Label(trigger, text="方向").grid(row=0, column=4, sticky=tk.W, padx=6, pady=6)
        ttk.Combobox(trigger, textvariable=self.trigger_slope_var, values=("POS", "NEG"), width=8).grid(row=0, column=5, padx=6, pady=6)
        ttk.Button(trigger, text="设置单次触发", command=self.setup_single_trigger_async).grid(row=0, column=6, padx=6, pady=6)
        ttk.Label(trigger, text="等待(s)").grid(row=0, column=7, sticky=tk.W, padx=6, pady=6)
        ttk.Entry(trigger, textvariable=self.arm_timeout_var, width=8).grid(row=0, column=8, padx=6, pady=6)
        ttk.Button(trigger, text="布防并自动保存", command=self.arm_single_trigger_async).grid(row=0, column=9, padx=6, pady=6)
        ttk.Label(trigger, text="POS=上升穿过阈值，NEG=下降穿过阈值；CH1=SW节点，CH2=输入电压").grid(
            row=1,
            column=0,
            columnspan=4,
            sticky=tk.W,
            padx=6,
            pady=(0, 6),
        )
        ttk.Label(trigger, text="提示：单次触发会让示波器等待事件，低速监控和单次触发建议二选一。").grid(
            row=1,
            column=4,
            columnspan=6,
            sticky=tk.W,
            padx=6,
            pady=(0, 6),
        )

        log_frame = ttk.LabelFrame(main, text="日志")
        log_frame.pack(fill=tk.BOTH, expand=True, pady=(10, 0))
        self.log_text = tk.Text(log_frame, height=18, wrap=tk.WORD)
        self.log_text.pack(fill=tk.BOTH, expand=True, padx=6, pady=6)

    def refresh_resources(self) -> None:
        """刷新 VISA 资源列表。"""
        try:
            resources = self.scope.list_resources()
            if self.resource_combo is not None:
                self.resource_combo["values"] = resources
            usb_resources = [item for item in resources if item.startswith("USB")]
            if usb_resources:
                self.resource_var.set(usb_resources[0])
            self.log(f"发现资源：{resources}")
        except Exception as exc:
            self.log(f"刷新资源失败：{exc}")

    def connect_scope(self) -> None:
        """连接示波器并显示型号。"""
        try:
            with self.scope_lock:
                idn = self.scope.connect(self.resource_var.get().strip())
            self.log(f"已连接：{idn}")
        except Exception as exc:
            messagebox.showerror("连接失败", str(exc))
            self.log(f"连接失败：{exc}")

    def choose_save_dir(self) -> None:
        """选择保存目录。"""
        selected = filedialog.askdirectory(initialdir=self.save_dir_var.get())
        if selected:
            self.save_dir_var.set(selected)

    def capture_once_async(self) -> None:
        """后台执行一次证据抓取，避免界面卡死。"""
        threading.Thread(target=self.capture_once_worker, daemon=True).start()

    def capture_once_worker(self, reason: str = "manual") -> None:
        """保存截图、测量摘要和波形 CSV。"""
        try:
            with self.scope_lock:
                files = self.capture_evidence(reason)
            self.log(f"抓取完成：{', '.join(str(path) for path in files)}")
        except Exception as exc:
            self.log(f"抓取失败：{exc}")

    def capture_evidence(self, reason: str) -> list[Path]:
        """执行实际证据保存动作。"""
        save_dir = self.monitor_session_dir if self.monitor_session_dir is not None else self.make_session_dir()
        timestamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S_%f")[:-3]
        prefix = self.build_capture_prefix(timestamp, reason)
        saved_files: list[Path] = []

        screenshot_path = save_dir / f"{prefix}_screen.png"
        self.scope.capture_screen_png(screenshot_path)
        saved_files.append(screenshot_path)

        summary_path = save_dir / f"{prefix}_summary.csv"
        with summary_path.open("w", newline="", encoding="utf-8-sig") as file:
            writer = csv.writer(file)
            writer.writerow([
                "channel",
                "signal",
                "vmax_v",
                "vmin_v",
                "vpp_v",
                "frequency_hz",
                "period_s",
                "positive_width_s",
                "negative_width_s",
                "positive_duty_percent",
                "negative_duty_percent",
            ])
            for channel in DEFAULT_CHANNELS:
                measurements = self.scope.read_measurements(channel)
                writer.writerow([
                    channel,
                    self.get_channel_signal_name(channel),
                    measurements["vmax"],
                    measurements["vmin"],
                    measurements["vpp"],
                    self.get_measurement_value(measurements, "frequency_hz"),
                    self.get_measurement_value(measurements, "period_s"),
                    self.get_measurement_value(measurements, "positive_width_s"),
                    self.get_measurement_value(measurements, "negative_width_s"),
                    self.get_measurement_value(measurements, "positive_duty_percent"),
                    self.get_measurement_value(measurements, "negative_duty_percent"),
                ])
        saved_files.append(summary_path)

        if self.capture_waveforms_var.get():
            for channel in DEFAULT_CHANNELS:
                waveform_path = save_dir / f"{prefix}_{channel}_{self.get_channel_file_name(channel)}.csv"
                times, voltages = self.scope.read_waveform_ascii(channel)
                with waveform_path.open("w", newline="", encoding="utf-8-sig") as file:
                    writer = csv.writer(file)
                    writer.writerow(["time_s", f"{channel}_{self.get_channel_signal_name(channel)}_voltage_v"])
                    writer.writerows(zip(times, voltages))
                saved_files.append(waveform_path)

        return saved_files

    def build_capture_prefix(self, timestamp: str, reason: str) -> str:
        """生成保存文件名前缀；监控期间优先归入同一个 session。"""
        safe_reason = self.sanitize_filename(reason)
        if self.monitor_session_prefix:
            return f"{self.monitor_session_prefix}_{safe_reason}_{timestamp}"
        return f"{timestamp}_{safe_reason}"

    def make_session_dir(self) -> Path:
        """创建按日期归档的保存目录。"""
        base_dir = Path(self.save_dir_var.get()).expanduser()
        day_dir = base_dir / dt.datetime.now().strftime("%Y%m%d")
        day_dir.mkdir(parents=True, exist_ok=True)
        return day_dir

    def start_monitor_session(self) -> None:
        """创建一次监控会话，用于结束时无条件保存数据。"""
        self.monitor_samples = []
        self.monitor_session_dir = self.make_session_dir()
        self.monitor_session_prefix = dt.datetime.now().strftime("%Y%m%d_%H%M%S_monitor")

    def finish_monitor_session(self, reason: str) -> None:
        """结束监控会话时保存采样记录和当前示波器证据。"""
        try:
            saved_files = self.save_monitor_samples(reason)
            with self.scope_lock:
                saved_files.extend(self.capture_evidence(reason))
            self.log(f"监控结束，已保存数据：{', '.join(str(path) for path in saved_files)}")
        except Exception as exc:
            self.log(f"监控结束保存失败：{exc}")
        finally:
            self.monitor_session_dir = None
            self.monitor_session_prefix = ""

    def save_monitor_samples(self, reason: str) -> list[Path]:
        """保存监控期间的低速测量记录。"""
        if self.monitor_session_dir is None:
            return []

        output_path = self.monitor_session_dir / f"{self.monitor_session_prefix}_{self.sanitize_filename(reason)}_samples.csv"
        with output_path.open("w", newline="", encoding="utf-8-sig") as file:
            writer = csv.writer(file)
            writer.writerow([
                "timestamp",
                "channel",
                "signal",
                "vmax_v",
                "vmin_v",
                "vpp_v",
                "frequency_hz",
                "period_s",
                "positive_width_s",
                "negative_width_s",
                "positive_duty_percent",
                "negative_duty_percent",
            ])
            for sample in self.monitor_samples:
                writer.writerow([
                    sample.get("timestamp", ""),
                    sample.get("channel", ""),
                    sample.get("signal", ""),
                    sample.get("vmax", ""),
                    sample.get("vmin", ""),
                    sample.get("vpp", ""),
                    sample.get("frequency_hz", ""),
                    sample.get("period_s", ""),
                    sample.get("positive_width_s", ""),
                    sample.get("negative_width_s", ""),
                    sample.get("positive_duty_percent", ""),
                    sample.get("negative_duty_percent", ""),
                ])

        return [output_path]

    def setup_single_trigger_async(self) -> None:
        """后台设置示波器单次触发。"""
        threading.Thread(target=self.setup_single_trigger_worker, daemon=True).start()

    def setup_single_trigger_worker(self) -> None:
        """设置示波器硬件单次触发。"""
        try:
            channel = self.trigger_channel_var.get().strip()
            level_v = float(self.trigger_level_var.get())
            slope = self.trigger_slope_var.get().strip()
            with self.scope_lock:
                self.scope.setup_single_trigger(channel, level_v, slope)
            self.log(f"已设置单次触发：{channel} {slope} {level_v:.3f}V")
        except Exception as exc:
            self.log(f"设置单次触发失败：{exc}")

    def arm_single_trigger_async(self) -> None:
        """后台执行单次触发布防，并在触发后自动保存证据。"""
        threading.Thread(target=self.arm_single_trigger_worker, daemon=True).start()

    def arm_single_trigger_worker(self) -> None:
        """设置单次触发，等待示波器完成捕捉后自动保存证据。"""
        try:
            channel = self.trigger_channel_var.get().strip()
            level_v = float(self.trigger_level_var.get())
            slope = self.trigger_slope_var.get().strip()
            timeout_text = self.arm_timeout_var.get().strip()
            timeout_s = float(timeout_text) if timeout_text else ARM_DEFAULT_TIMEOUT_S
            deadline = time.monotonic() + max(1.0, timeout_s)
            last_status = ""

            with self.scope_lock:
                self.scope.setup_single_trigger(channel, level_v, slope)
            self.log(f"已布防：{channel} {slope} {level_v:.3f}V，等待触发后自动保存")

            while time.monotonic() < deadline:
                with self.scope_lock:
                    status = self.scope.query_trigger_status()

                if status != last_status:
                    self.log(f"触发状态：{status}")
                    last_status = status

                if status in ("STOP", "TD"):
                    with self.scope_lock:
                        files = self.capture_evidence(f"armed_{channel}_{slope}_{level_v:.3f}V".replace(".", "p"))
                    self.log(f"单次触发已完成，自动保存证据：{', '.join(str(path) for path in files)}")
                    return

                time.sleep(ARM_POLL_INTERVAL_S)

            self.log("单次触发等待超时：未检测到 STOP/TD 状态，未自动保存")
        except Exception as exc:
            self.log(f"布防并自动保存失败：{exc}")

    def toggle_monitor(self) -> None:
        """开始或停止低速阈值监控。"""
        if self.monitor_thread is not None and self.monitor_thread.is_alive():
            self.monitor_stop.set()
            if self.monitor_button is not None:
                self.monitor_button.config(text="停止中...", state=tk.DISABLED)
            self.log("已请求结束监控，正在保存当前数据...")
            return

        self.monitor_stop.clear()
        self.start_monitor_session()
        self.monitor_thread = threading.Thread(target=self.monitor_worker, daemon=True)
        self.monitor_thread.start()
        if self.monitor_button is not None:
            self.monitor_button.config(text="停止监控", state=tk.NORMAL)
        self.log("已开始低速阈值监控")

    def monitor_worker(self) -> None:
        """低速轮询测量值，超过阈值后自动抓证据。"""
        try:
            channel = self.monitor_channel_var.get().strip()
            high_threshold = self.parse_optional_float(self.high_threshold_var.get())
            low_threshold = self.parse_optional_float(self.low_threshold_var.get())
            interval_s = max(0.2, float(self.monitor_interval_var.get()))
            invalid_count = 0

            if high_threshold is None and low_threshold is None:
                self.log("监控未启动：高阈值和低阈值至少填一个")
                return

            while not self.monitor_stop.is_set():
                with self.scope_lock:
                    measurements = self.scope.read_measurements(channel)

                vmax = measurements["vmax"]
                vmin = measurements["vmin"]
                vpp = measurements["vpp"]
                self.monitor_samples.append({
                    "timestamp": dt.datetime.now().isoformat(timespec="milliseconds"),
                    "channel": channel,
                    "signal": self.get_channel_signal_name(channel),
                    "vmax": "" if math.isnan(vmax) else vmax,
                    "vmin": "" if math.isnan(vmin) else vmin,
                    "vpp": "" if math.isnan(vpp) else vpp,
                    "frequency_hz": self.get_measurement_value(measurements, "frequency_hz"),
                    "period_s": self.get_measurement_value(measurements, "period_s"),
                    "positive_width_s": self.get_measurement_value(measurements, "positive_width_s"),
                    "negative_width_s": self.get_measurement_value(measurements, "negative_width_s"),
                    "positive_duty_percent": self.get_measurement_value(measurements, "positive_duty_percent"),
                    "negative_duty_percent": self.get_measurement_value(measurements, "negative_duty_percent"),
                })
                self.log(f"{channel} vmax={self.format_voltage(vmax)} vmin={self.format_voltage(vmin)}")

                if math.isnan(vmax) and math.isnan(vmin):
                    invalid_count += 1
                    if invalid_count == MONITOR_INVALID_HINT_COUNT:
                        self.log("连续读到无效值：请确认通道已打开、有有效波形；如果刚设置了单次触发，示波器可能正在等待触发。")
                    self.monitor_stop.wait(interval_s)
                    continue

                invalid_count = 0

                over_high = high_threshold is not None and not math.isnan(vmax) and vmax >= high_threshold
                under_low = low_threshold is not None and not math.isnan(vmin) and vmin <= low_threshold

                if over_high or under_low:
                    reason_parts = []
                    if over_high:
                        reason_parts.append(f"high_{high_threshold:.3f}V")
                    if under_low:
                        reason_parts.append(f"low_{low_threshold:.3f}V")
                    reason = "_".join(reason_parts).replace(".", "p")
                    with self.scope_lock:
                        files = self.capture_evidence(reason)
                    self.log(f"阈值触发，已保存证据：{', '.join(str(path) for path in files)}")
                    if self.stop_after_capture_var.get():
                        break

                self.monitor_stop.wait(interval_s)
        except Exception as exc:
            self.log(f"监控异常：{exc}")
        finally:
            should_save_on_stop = self.monitor_session_dir is not None
            self.monitor_stop.set()
            if should_save_on_stop:
                self.finish_monitor_session("stop")
            self.log("已结束监控")
            self.root.after(0, self.reset_monitor_button)

    def reset_monitor_button(self) -> None:
        """恢复监控按钮文本。"""
        if self.monitor_button is not None:
            self.monitor_button.config(text="开始监控", state=tk.NORMAL)

    def force_stop_monitor_connection(self) -> None:
        """停止监控时强制断开 VISA 连接，避免等待长时间读取超时。"""
        try:
            self.scope.force_close()
            self.log("已中断示波器读取；如需继续使用，请重新点击连接")
        except Exception as exc:
            self.log(f"中断示波器读取失败：{exc}")

    @staticmethod
    def sanitize_filename(text: str) -> str:
        """清理文件名中的特殊字符，避免保存失败。"""
        cleaned = re.sub(r"[^0-9A-Za-z_\-\u4e00-\u9fff]+", "_", text)
        return cleaned.strip("_") or "capture"

    @staticmethod
    def parse_optional_float(text: str) -> float | None:
        """解析可选浮点数，空字符串表示不启用该阈值。"""
        text = text.strip()
        if not text:
            return None
        return float(text)

    @staticmethod
    def format_voltage(value: float) -> str:
        """格式化电压显示；NaN 表示通道未打开或未测到有效波形。"""
        if math.isnan(value):
            return "无效"
        return f"{value:.3f}V"

    @staticmethod
    def get_measurement_value(measurements: dict[str, float], name: str) -> float | str:
        """读取测量值；不存在或无效时写空字符串，方便 CSV 查看。"""
        value = measurements.get(name, math.nan)
        if math.isnan(value):
            return ""
        return value

    @staticmethod
    def get_channel_signal_name(channel: str) -> str:
        """返回通道对应的被测信号名称，用于日志和 CSV 摘要。"""
        return CHANNEL_SIGNAL_NAMES.get(channel, "未知信号")

    @staticmethod
    def get_channel_file_name(channel: str) -> str:
        """返回通道对应的英文文件名片段，避免中文路径兼容问题。"""
        return CHANNEL_FILE_NAMES.get(channel, "unknown_signal")

    def log(self, message: str) -> None:
        """线程安全写入日志队列。"""
        timestamp = dt.datetime.now().strftime("%H:%M:%S")
        self.log_queue.put(f"[{timestamp}] {message}")

    def flush_log_queue(self) -> None:
        """把后台线程日志刷新到界面文本框。"""
        while True:
            try:
                message = self.log_queue.get_nowait()
            except queue.Empty:
                break
            self.log_text.insert(tk.END, message + os.linesep)
            self.log_text.see(tk.END)
        self.root.after(100, self.flush_log_queue)

    def close(self) -> None:
        """关闭窗口前停止监控并释放示波器连接。"""
        self.monitor_stop.set()
        with self.scope_lock:
            self.scope.close()


def main() -> None:
    """程序入口，启动 Tkinter 主循环。"""
    root = tk.Tk()
    app = ScopeToolApp(root)
    root.protocol("WM_DELETE_WINDOW", lambda: (app.close(), root.destroy()))
    root.mainloop()


if __name__ == "__main__":
    main()
