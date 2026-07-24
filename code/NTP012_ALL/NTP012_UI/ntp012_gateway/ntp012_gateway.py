#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
NTP012 电脑网关第一版。

功能：
1. 自动扫描 Windows COM 口，并用 Modbus RTU 探测帧匹配 NTP012 底层板。
2. 支持手动指定 COM 口连接。
3. 支持透传发送 HEX 或文本数据，接收数据在网页日志中显示。
4. 电脑监听局域网地址，手机连电脑热点后可以访问网页管理界面。

运行：
    python ntp012_gateway.py
    python ntp012_gateway.py --port COM5 --baud 115200

说明：
    本文件不改变底层协议。第一版只做串口网关和调试界面，后续手机端 UI 可以
    通过 HTTP 接口接入，也可以把这里的透传接口替换为 Modbus 轮询接口。
"""

from __future__ import annotations

import argparse
import json
import re
import socket
import sys
import threading
import time
from collections import deque
from dataclasses import dataclass, field
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Any
from urllib.parse import parse_qs, urlparse

try:
    import serial
    import serial.tools.list_ports
except ModuleNotFoundError:
    serial = None


DEFAULT_HOST = "0.0.0.0"
DEFAULT_WEB_PORT = 8080
DEFAULT_BAUD = 115200
DEFAULT_SLAVE_ID = 1
DEFAULT_SERIAL_TIMEOUT_S = 0.15
MAX_LOG_ITEMS = 400
MAX_SEND_BYTES = 512
COM_SCAN_LIMIT = 64
MODBUS_READ_INPUT_REGS = 0x04
MODBUS_WRITE_MULTI_REGS = 0x10
REG_SYS_CONTROL = 0x0000
REG_UI_READ_START = 0x0000
REG_UI_READ_COUNT = 0x002C
REG_UI_CURRENT_STATUS = 0x0001
REG_UI_SYSTEM_VOLTAGE_10X = 0x0004
REG_UI_SYSTEM_CURRENT_10X = 0x0005
REG_UI_STACK_VOLTAGE_10X = 0x0006
REG_UI_STACK_CURRENT_10X = 0x0007
REG_UI_CURRENT_FAULT_CODE = 0x000C
REG_UI_ACTIVE_FAULT_BITS_LOW = 0x002A
REG_UI_ACTIVE_FAULT_BITS_HIGH = 0x002B
CMD_SHUTDOWN = 0x0055
CMD_POWERON = 0x00AA


def modbus_crc16(data: bytes) -> int:
    """计算 Modbus RTU CRC16，返回低字节在前的 16 位值。"""
    crc = 0xFFFF
    for item in data:
        crc ^= item
        for _ in range(8):
            if (crc & 0x0001) != 0:
                crc = (crc >> 1) ^ 0xA001
            else:
                crc >>= 1
    return crc & 0xFFFF


def append_crc(data: bytes) -> bytes:
    """给 Modbus RTU 帧追加 CRC 低字节和高字节。"""
    crc = modbus_crc16(data)
    return data + bytes((crc & 0xFF, (crc >> 8) & 0xFF))


def check_crc(frame: bytes) -> bool:
    """检查 Modbus RTU 响应帧 CRC 是否正确。"""
    if len(frame) < 5:
        return False
    expected = modbus_crc16(frame[:-2])
    got = frame[-2] | (frame[-1] << 8)
    return expected == got


def bytes_to_hex(data: bytes) -> str:
    """把字节流格式化成空格分隔的大写 HEX 字符串。"""
    return " ".join(f"{item:02X}" for item in data)


def parse_hex_text(text: str) -> bytes:
    """解析网页输入的 HEX 字符串，允许空格、逗号、0x 前缀和换行。"""
    tokens = re.findall(r"(?:0x)?[0-9a-fA-F]{1,2}", text)
    if not tokens:
        raise ValueError("没有可发送的 HEX 字节")
    data = bytes(int(token.replace("0x", "").replace("0X", ""), 16) for token in tokens)
    if len(data) > MAX_SEND_BYTES:
        raise ValueError(f"单次透传最多 {MAX_SEND_BYTES} 字节")
    return data


@dataclass
class LogItem:
    """网页日志项。"""
    seq: int
    ts: float
    direction: str
    text: str


@dataclass
class GatewayState:
    """网关运行状态，所有字段都由 lock 保护。"""
    lock: threading.Lock = field(default_factory=threading.Lock)
    io_lock: threading.Lock = field(default_factory=threading.Lock)
    ser: Any | None = None
    port: str | None = None
    baud: int = DEFAULT_BAUD
    connected: bool = False
    rx_thread: threading.Thread | None = None
    stop_rx: threading.Event = field(default_factory=threading.Event)
    log_seq: int = 0
    logs: deque[LogItem] = field(default_factory=lambda: deque(maxlen=MAX_LOG_ITEMS))
    last_error: str = ""

    def add_log(self, direction: str, text: str) -> None:
        """追加一条网页日志，限制最大数量避免长时间运行占用内存。"""
        with self.lock:
            self.log_seq += 1
            self.logs.append(LogItem(self.log_seq, time.time(), direction, text))

    def snapshot(self) -> dict[str, Any]:
        """获取当前连接状态快照。"""
        with self.lock:
            return {
                "connected": self.connected,
                "port": self.port,
                "baud": self.baud,
                "last_error": self.last_error,
                "log_seq": self.log_seq,
                "has_pyserial": serial is not None,
            }


STATE = GatewayState()


def list_ports() -> list[str]:
    """列出可用 COM 口；pyserial 不可用时返回空列表。"""
    if serial is None:
        return []
    ports = [item.device for item in serial.tools.list_ports.comports()]
    if ports:
        return sorted(ports, key=lambda name: (len(name), name))
    return [f"COM{index}" for index in range(1, COM_SCAN_LIMIT + 1)]


def build_probe_frames(slave_id: int) -> list[bytes]:
    """构造自动扫描用 Modbus 探测帧，读保持寄存器和输入寄存器各试一次。"""
    slave = slave_id & 0xFF
    read_holding = append_crc(bytes((slave, 0x03, 0x00, 0x00, 0x00, 0x01)))
    read_input = append_crc(bytes((slave, 0x04, 0x00, 0x00, 0x00, 0x01)))
    return [read_holding, read_input]


def looks_like_modbus_response(frame: bytes, slave_id: int) -> bool:
    """判断响应是否像目标板返回的 Modbus RTU 帧，正常响应和异常响应都算匹配。"""
    if len(frame) < 5:
        return False
    if frame[0] != (slave_id & 0xFF):
        return False
    if check_crc(frame) is False:
        return False
    func = frame[1]
    return func in (0x03, 0x04, 0x83, 0x84)


def probe_port(port: str, baud: int, slave_id: int) -> bool:
    """打开一个 COM 口并发送探测帧，收到有效 Modbus 响应即认为匹配。"""
    if serial is None:
        return False
    try:
        with serial.Serial(port=port, baudrate=baud, bytesize=8, parity="N", stopbits=1,
                           timeout=DEFAULT_SERIAL_TIMEOUT_S, write_timeout=0.3) as ser:
            for frame in build_probe_frames(slave_id):
                ser.reset_input_buffer()
                ser.write(frame)
                ser.flush()
                time.sleep(0.08)
                response = ser.read(64)
                if looks_like_modbus_response(response, slave_id):
                    return True
    except Exception:
        return False
    return False


def rx_loop() -> None:
    """串口接收线程，持续读取字节并写入网页日志。"""
    while STATE.stop_rx.is_set() is False:
        with STATE.lock:
            ser = STATE.ser
        if ser is None:
            time.sleep(0.05)
            continue
        try:
            with STATE.io_lock:
                data = ser.read(256)
            if data:
                STATE.add_log("rx", bytes_to_hex(data))
        except Exception as exc:
            STATE.add_log("err", f"串口接收失败：{exc}")
            disconnect_serial()
            break


def connect_serial(port: str, baud: int) -> None:
    """连接指定 COM 口，启动后台接收线程。"""
    if serial is None:
        raise RuntimeError("缺少 pyserial，请先执行：python -m pip install -r requirements.txt")
    disconnect_serial()
    try:
        ser = serial.Serial(port=port, baudrate=baud, bytesize=8, parity="N", stopbits=1,
                            timeout=0.05, write_timeout=0.5)
    except Exception as exc:
        with STATE.lock:
            STATE.last_error = str(exc)
        raise

    with STATE.lock:
        STATE.ser = ser
        STATE.port = port
        STATE.baud = baud
        STATE.connected = True
        STATE.last_error = ""
        STATE.stop_rx.clear()
        STATE.rx_thread = threading.Thread(target=rx_loop, name="serial-rx", daemon=True)
        STATE.rx_thread.start()
    STATE.add_log("sys", f"已连接 {port} @ {baud}")


def disconnect_serial() -> None:
    """断开当前串口连接。"""
    with STATE.lock:
        ser = STATE.ser
        STATE.ser = None
        STATE.connected = False
        STATE.stop_rx.set()
        STATE.port = None
    if ser is not None:
        try:
            ser.close()
        except Exception:
            pass


def auto_scan_and_connect(baud: int, slave_id: int) -> str:
    """自动扫描 COM 口，找到 NTP012 后直接连接。"""
    ports = list_ports()
    if not ports:
        raise RuntimeError("未找到 COM 口，或 pyserial 未安装")
    for port in ports:
        STATE.add_log("scan", f"探测 {port} @ {baud}")
        if probe_port(port, baud, slave_id):
            connect_serial(port, baud)
            STATE.add_log("scan", f"匹配成功：{port}")
            return port
    raise RuntimeError("未扫描到 NTP012 Modbus 响应")


def send_bytes(data: bytes) -> None:
    """向当前串口发送字节流。"""
    with STATE.lock:
        ser = STATE.ser
        connected = STATE.connected
    if (ser is None) or (connected is False):
        raise RuntimeError("串口未连接")
    with STATE.io_lock:
        ser.write(data)
        ser.flush()
    STATE.add_log("tx", bytes_to_hex(data))


def serial_transaction(request: bytes, func: int, normal_len: int, timeout_s: float = 0.45) -> bytes:
    """发送一帧 Modbus 请求并等待响应，避免后台接收线程抢走协议响应。"""
    with STATE.lock:
        ser = STATE.ser
        connected = STATE.connected
    if (ser is None) or (connected is False):
        raise RuntimeError("串口未连接")

    response = bytearray()
    deadline = time.monotonic() + timeout_s
    with STATE.io_lock:
        ser.reset_input_buffer()
        ser.write(request)
        ser.flush()
        STATE.add_log("tx", bytes_to_hex(request))
        while time.monotonic() < deadline:
            chunk = ser.read(max(1, normal_len - len(response)))
            if chunk:
                response.extend(chunk)
                if (len(response) >= normal_len) and check_crc(bytes(response[:normal_len])):
                    break
                if (len(response) >= 5) and (response[1] == ((func | 0x80) & 0xFF)) and check_crc(bytes(response[:5])):
                    break
            else:
                time.sleep(0.01)

    if not response:
        raise RuntimeError("Modbus 响应超时")
    frame = bytes(response)
    STATE.add_log("rx", bytes_to_hex(frame))
    if (len(frame) >= 5) and (frame[1] == ((func | 0x80) & 0xFF)) and check_crc(frame[:5]):
        raise RuntimeError(f"Modbus 异常响应：0x{frame[2]:02X}")
    return frame


def read_input_registers(start: int, count: int, slave_id: int = DEFAULT_SLAVE_ID) -> list[int]:
    """读取底层输入寄存器，当前手机快照只用 0x04 功能码。"""
    if (count <= 0) or (count > 0x7D):
        raise ValueError("读取寄存器数量非法")
    slave = slave_id & 0xFF
    request = append_crc(bytes((
        slave,
        MODBUS_READ_INPUT_REGS,
        (start >> 8) & 0xFF,
        start & 0xFF,
        (count >> 8) & 0xFF,
        count & 0xFF,
    )))
    expected_len = 5 + (count * 2)
    frame = serial_transaction(request, MODBUS_READ_INPUT_REGS, expected_len)
    if len(frame) < expected_len:
        raise RuntimeError("Modbus 输入寄存器响应长度不足")
    if (frame[0] != slave) or (frame[1] != MODBUS_READ_INPUT_REGS):
        raise RuntimeError("Modbus 输入寄存器响应头不匹配")
    if frame[2] != (count * 2):
        raise RuntimeError("Modbus 输入寄存器字节数不匹配")
    if check_crc(frame[:expected_len]) is False:
        raise RuntimeError("Modbus 输入寄存器 CRC 错误")
    return [(frame[3 + (index * 2)] << 8) | frame[4 + (index * 2)] for index in range(count)]


def write_holding_registers(start: int, values: list[int], slave_id: int = DEFAULT_SLAVE_ID) -> None:
    """用 0x10 写保持寄存器，开机/关机沿用底层现有控制语义。"""
    if not values:
        raise ValueError("写寄存器数量不能为空")
    if len(values) > 0x7B:
        raise ValueError("写寄存器数量过多")
    slave = slave_id & 0xFF
    count = len(values)
    payload = bytearray((
        slave,
        MODBUS_WRITE_MULTI_REGS,
        (start >> 8) & 0xFF,
        start & 0xFF,
        (count >> 8) & 0xFF,
        count & 0xFF,
        count * 2,
    ))
    for value in values:
        payload.extend(((value >> 8) & 0xFF, value & 0xFF))
    frame = serial_transaction(append_crc(bytes(payload)), MODBUS_WRITE_MULTI_REGS, 8)
    if len(frame) < 8:
        raise RuntimeError("Modbus 写寄存器响应长度不足")
    if (frame[0] != slave) or (frame[1] != MODBUS_WRITE_MULTI_REGS):
        raise RuntimeError("Modbus 写寄存器响应头不匹配")
    if check_crc(frame[:8]) is False:
        raise RuntimeError("Modbus 写寄存器 CRC 错误")
    ack_start = (frame[2] << 8) | frame[3]
    ack_count = (frame[4] << 8) | frame[5]
    if (ack_start != start) or (ack_count != count):
        raise RuntimeError("Modbus 写寄存器 ACK 不匹配")


def build_phone_snapshot() -> dict[str, Any]:
    """读取手机页所需的最小实时数据，并在网关侧计算功率。"""
    regs = read_input_registers(REG_UI_READ_START, REG_UI_READ_COUNT)

    def reg(addr: int) -> int:
        return regs[addr - REG_UI_READ_START]

    system_voltage_v = reg(REG_UI_SYSTEM_VOLTAGE_10X) / 10.0
    system_current_a = reg(REG_UI_SYSTEM_CURRENT_10X) / 10.0
    stack_voltage_v = reg(REG_UI_STACK_VOLTAGE_10X) / 10.0
    stack_current_a = reg(REG_UI_STACK_CURRENT_10X) / 10.0
    fault_bits = (reg(REG_UI_ACTIVE_FAULT_BITS_HIGH) << 16) | reg(REG_UI_ACTIVE_FAULT_BITS_LOW)
    return {
        "system_status_code": reg(REG_UI_CURRENT_STATUS),
        "system_voltage_v": system_voltage_v,
        "system_current_a": system_current_a,
        "system_power_w": round(system_voltage_v * system_current_a, 1),
        "stack_voltage_v": stack_voltage_v,
        "stack_current_a": stack_current_a,
        "stack_power_w": round(stack_voltage_v * stack_current_a, 1),
        "current_fault_code": reg(REG_UI_CURRENT_FAULT_CODE),
        "active_fault_bits": fault_bits,
        "active_fault_bits_low": reg(REG_UI_ACTIVE_FAULT_BITS_LOW),
        "active_fault_bits_high": reg(REG_UI_ACTIVE_FAULT_BITS_HIGH),
    }


def send_control_command(cmd: str) -> None:
    """发送手机页开关机命令，只开放 start/stop 两个动作。"""
    cmd_map = {
        "start": CMD_POWERON,
        "stop": CMD_SHUTDOWN,
        "shutdown": CMD_SHUTDOWN,
    }
    value = cmd_map.get(cmd)
    if value is None:
        raise ValueError("只支持 start / stop")
    write_holding_registers(REG_SYS_CONTROL, [value])


def json_response(handler: BaseHTTPRequestHandler, status: int, data: dict[str, Any]) -> None:
    """返回 JSON 响应。"""
    body = json.dumps(data, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(body)))
    handler.send_header("Access-Control-Allow-Origin", "*")
    handler.end_headers()
    handler.wfile.write(body)


def read_json_body(handler: BaseHTTPRequestHandler) -> dict[str, Any]:
    """读取 POST JSON 请求体。"""
    length = int(handler.headers.get("Content-Length", "0"))
    if length <= 0:
        return {}
    body = handler.rfile.read(length)
    return json.loads(body.decode("utf-8"))


def get_lan_hint() -> str:
    """获取一个可能的局域网访问地址，用于启动提示。"""
    try:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.connect(("8.8.8.8", 80))
        ip = sock.getsockname()[0]
        sock.close()
        return ip
    except Exception:
        return "127.0.0.1"


INDEX_HTML = r"""<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <title>NTP012 Gateway</title>
  <style>
    :root { color-scheme: light; --blue:#2563eb; --ink:#172033; --muted:#64748b; --line:#dbe5f1; --bg:#f5f8fc; }
    * { box-sizing: border-box; }
    body { margin: 0; font-family: "Microsoft YaHei", Arial, sans-serif; background: var(--bg); color: var(--ink); }
    header { padding: 18px 22px; background: #fff; border-bottom: 1px solid var(--line); display: flex; justify-content: space-between; align-items: center; gap: 12px; }
    h1 { margin: 0; font-size: 20px; }
    main { padding: 18px; max-width: 1120px; margin: 0 auto; }
    .grid { display: grid; grid-template-columns: 360px 1fr; gap: 16px; }
    .panel { background: #fff; border: 1px solid var(--line); border-radius: 8px; padding: 16px; }
    .row { display: flex; gap: 8px; align-items: center; margin: 10px 0; flex-wrap: wrap; }
    label { font-size: 13px; color: var(--muted); display: block; margin-bottom: 6px; }
    input, select, textarea { width: 100%; border: 1px solid var(--line); border-radius: 6px; padding: 10px; font-size: 15px; background:#fff; color:var(--ink); }
    textarea { min-height: 120px; font-family: Consolas, monospace; resize: vertical; }
    button { border: 0; border-radius: 6px; padding: 10px 13px; font-weight: 700; cursor: pointer; background: var(--blue); color: #fff; }
    button.secondary { background: #e8eef7; color: #203047; }
    button.danger { background: #ef4444; }
    button:disabled { opacity: .55; cursor: not-allowed; }
    .status { padding: 7px 10px; border-radius: 999px; font-size: 13px; background:#eef2ff; color:#334155; }
    .ok { background:#dcfce7; color:#166534; }
    .bad { background:#fee2e2; color:#991b1b; }
    .log { height: 520px; overflow: auto; background:#0f172a; color:#dbeafe; border-radius: 8px; padding: 12px; font-family: Consolas, monospace; font-size: 13px; }
    .log div { white-space: pre-wrap; line-height: 1.55; }
    .rx { color:#93c5fd; } .tx { color:#fde68a; } .sys,.scan { color:#86efac; } .err { color:#fca5a5; }
    .hint { color: var(--muted); font-size: 13px; line-height: 1.6; }
    .cards { display:grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap:10px; margin: 10px 0 14px; }
    .metric { border:1px solid var(--line); border-radius:8px; padding:12px; background:#fbfdff; }
    .metric span { display:block; color:var(--muted); font-size:13px; margin-bottom:6px; }
    .metric strong { font-size:24px; }
    .actions { display:flex; gap:10px; flex-wrap:wrap; margin: 10px 0 14px; }
    .fault { border:1px solid var(--line); border-radius:8px; padding:12px; background:#fff7ed; color:#9a3412; font-weight:700; }
    @media (max-width: 820px) { .grid { grid-template-columns: 1fr; } header { align-items:flex-start; flex-direction: column; } .log { height: 360px; } }
  </style>
</head>
<body>
<header>
  <div>
    <h1>NTP012 电脑网关</h1>
    <div class="hint">485 / 无线485透明串口 → 电脑网关 → 手机网页</div>
  </div>
  <div id="status" class="status">检查中</div>
</header>
<main>
  <div class="grid">
    <section class="panel">
      <h2>串口连接</h2>
      <div class="row">
        <button onclick="scanPorts()">刷新串口</button>
        <button onclick="autoScan()">自动匹配</button>
        <button class="danger" onclick="disconnectPort()">断开</button>
      </div>
      <label>串口</label>
      <select id="port"></select>
      <div class="row">
        <div style="flex:1">
          <label>波特率</label>
          <input id="baud" value="115200" />
        </div>
        <div style="flex:1">
          <label>设备地址</label>
          <input id="slave" value="1" />
        </div>
      </div>
      <button onclick="connectPort()">连接指定串口</button>
      <p class="hint">自动匹配会发送 Modbus RTU 读寄存器探测帧；正常响应和异常响应都算匹配。</p>

      <h2>透传发送</h2>
      <label>发送模式</label>
      <select id="mode">
        <option value="hex">HEX</option>
        <option value="text">文本</option>
      </select>
      <label>数据</label>
      <textarea id="sendData" placeholder="例如：01 03 00 00 00 01 84 0A"></textarea>
      <div class="row">
        <button onclick="sendData()">发送</button>
        <button class="secondary" onclick="clearLogs()">清日志</button>
      </div>
    </section>
    <section class="panel">
      <h2>手机简版控制</h2>
      <div class="cards">
        <div class="metric"><span>系统电压</span><strong id="sysV">--</strong> V</div>
        <div class="metric"><span>系统电流</span><strong id="sysI">--</strong> A</div>
        <div class="metric"><span>系统功率</span><strong id="sysP">--</strong> W</div>
        <div class="metric"><span>电堆电压</span><strong id="stackV">--</strong> V</div>
        <div class="metric"><span>电堆电流</span><strong id="stackI">--</strong> A</div>
        <div class="metric"><span>电堆功率</span><strong id="stackP">--</strong> W</div>
      </div>
      <div id="fault" class="fault">当前错误码：--</div>
      <div class="actions">
        <button onclick="controlCommand('start')">开机</button>
        <button class="danger" onclick="controlCommand('stop')">关机</button>
        <button class="secondary" onclick="refreshSnapshot()">刷新数据</button>
      </div>
      <h2>收发日志</h2>
      <div id="log" class="log"></div>
    </section>
  </div>
</main>
<script>
let lastSeq = 0;

async function api(path, options = {}) {
  const res = await fetch(path, options);
  const data = await res.json();
  if (!data.ok) throw new Error(data.error || "请求失败");
  return data;
}

function intValue(id, fallback) {
  const n = parseInt(document.getElementById(id).value, 10);
  return Number.isFinite(n) ? n : fallback;
}

async function refreshStatus() {
  try {
    const data = await api("/api/status");
    const s = data.status;
    const el = document.getElementById("status");
    if (!s.has_pyserial) {
      el.textContent = "缺少 pyserial";
      el.className = "status bad";
    } else if (s.connected) {
      el.textContent = `已连接 ${s.port} / ${s.baud}`;
      el.className = "status ok";
    } else {
      el.textContent = "未连接";
      el.className = "status";
    }
  } catch (e) {
    document.getElementById("status").textContent = e.message;
  }
}

async function scanPorts() {
  const data = await api("/api/ports");
  const port = document.getElementById("port");
  port.innerHTML = "";
  data.ports.forEach(name => {
    const opt = document.createElement("option");
    opt.value = name;
    opt.textContent = name;
    port.appendChild(opt);
  });
}

async function autoScan() {
  const baud = intValue("baud", 115200);
  const slave = intValue("slave", 1);
  await api("/api/scan", {method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({baud, slave})});
  await refreshStatus();
}

async function connectPort() {
  const port = document.getElementById("port").value;
  const baud = intValue("baud", 115200);
  await api("/api/connect", {method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({port, baud})});
  await refreshStatus();
}

async function disconnectPort() {
  await api("/api/disconnect", {method:"POST"});
  await refreshStatus();
}

async function sendData() {
  const mode = document.getElementById("mode").value;
  const data = document.getElementById("sendData").value;
  await api("/api/send", {method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({mode, data})});
}

function setText(id, value) {
  document.getElementById(id).textContent = value;
}

async function refreshSnapshot() {
  try {
    const data = await api("/api/snapshot");
    const s = data.snapshot;
    setText("sysV", s.system_voltage_v.toFixed(1));
    setText("sysI", s.system_current_a.toFixed(1));
    setText("sysP", s.system_power_w.toFixed(1));
    setText("stackV", s.stack_voltage_v.toFixed(1));
    setText("stackI", s.stack_current_a.toFixed(1));
    setText("stackP", s.stack_power_w.toFixed(1));
    document.getElementById("fault").textContent =
      `当前错误码：0x${s.current_fault_code.toString(16).padStart(4, "0").toUpperCase()}，故障位：0x${s.active_fault_bits.toString(16).padStart(8, "0").toUpperCase()}`;
  } catch (e) {
    document.getElementById("fault").textContent = `当前错误码：读取失败（${e.message}）`;
  }
}

async function controlCommand(cmd) {
  await api("/api/control", {method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({cmd})});
  setTimeout(refreshSnapshot, 300);
}

function appendLog(item) {
  const log = document.getElementById("log");
  const div = document.createElement("div");
  div.className = item.direction;
  const ts = new Date(item.ts * 1000).toLocaleTimeString();
  div.textContent = `[${item.seq}] ${ts} ${item.direction.toUpperCase()} ${item.text}`;
  log.appendChild(div);
  log.scrollTop = log.scrollHeight;
}

async function pollLogs() {
  try {
    const data = await api(`/api/logs?since=${lastSeq}`);
    data.logs.forEach(item => {
      lastSeq = Math.max(lastSeq, item.seq);
      appendLog(item);
    });
  } catch (e) {
    appendLog({seq:lastSeq, ts:Date.now()/1000, direction:"err", text:e.message});
  }
}

function clearLogs() {
  document.getElementById("log").innerHTML = "";
  lastSeq = 0;
}

scanPorts().catch(e => appendLog({seq:0, ts:Date.now()/1000, direction:"err", text:e.message}));
refreshStatus();
setInterval(refreshStatus, 1200);
setInterval(pollLogs, 500);
setInterval(refreshSnapshot, 1000);
</script>
</body>
</html>
"""


class GatewayHandler(BaseHTTPRequestHandler):
    """HTTP API 和内置网页处理器。"""

    def log_message(self, fmt: str, *args: Any) -> None:
        """减少控制台刷屏，只保留关键启动信息。"""
        return

    def do_OPTIONS(self) -> None:
        """支持浏览器预检请求。"""
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Access-Control-Allow-Methods", "GET,POST,OPTIONS")
        self.end_headers()

    def do_GET(self) -> None:
        """处理网页和 GET API。"""
        parsed = urlparse(self.path)
        if parsed.path == "/":
            body = INDEX_HTML.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if parsed.path == "/api/status":
            json_response(self, 200, {"ok": True, "status": STATE.snapshot()})
            return

        if parsed.path == "/api/ports":
            json_response(self, 200, {"ok": True, "ports": list_ports()})
            return

        if parsed.path == "/api/logs":
            query = parse_qs(parsed.query)
            since = int(query.get("since", ["0"])[0])
            with STATE.lock:
                logs = [
                    {"seq": item.seq, "ts": item.ts, "direction": item.direction, "text": item.text}
                    for item in STATE.logs
                    if item.seq > since
                ]
            json_response(self, 200, {"ok": True, "logs": logs})
            return

        if parsed.path == "/api/snapshot":
            json_response(self, 200, {"ok": True, "snapshot": build_phone_snapshot()})
            return

        json_response(self, 404, {"ok": False, "error": "未知路径"})

    def do_POST(self) -> None:
        """处理 POST API。"""
        try:
            parsed = urlparse(self.path)
            data = read_json_body(self)

            if parsed.path == "/api/connect":
                port = str(data.get("port", "")).strip()
                baud = int(data.get("baud", DEFAULT_BAUD))
                if port == "":
                    raise ValueError("串口不能为空")
                connect_serial(port, baud)
                json_response(self, 200, {"ok": True})
                return

            if parsed.path == "/api/disconnect":
                disconnect_serial()
                STATE.add_log("sys", "已断开")
                json_response(self, 200, {"ok": True})
                return

            if parsed.path == "/api/scan":
                baud = int(data.get("baud", DEFAULT_BAUD))
                slave_id = int(data.get("slave", DEFAULT_SLAVE_ID))
                port = auto_scan_and_connect(baud, slave_id)
                json_response(self, 200, {"ok": True, "port": port})
                return

            if parsed.path == "/api/send":
                mode = str(data.get("mode", "hex"))
                text = str(data.get("data", ""))
                if mode == "text":
                    payload = text.encode("utf-8")
                    if len(payload) > MAX_SEND_BYTES:
                        raise ValueError(f"单次透传最多 {MAX_SEND_BYTES} 字节")
                else:
                    payload = parse_hex_text(text)
                send_bytes(payload)
                json_response(self, 200, {"ok": True, "bytes": len(payload)})
                return

            if parsed.path == "/api/control":
                cmd = str(data.get("cmd", "")).strip().lower()
                send_control_command(cmd)
                json_response(self, 200, {"ok": True, "cmd": cmd})
                return

            json_response(self, 404, {"ok": False, "error": "未知路径"})
        except Exception as exc:
            with STATE.lock:
                STATE.last_error = str(exc)
            STATE.add_log("err", str(exc))
            json_response(self, 400, {"ok": False, "error": str(exc)})


def run_server(host: str, port: int) -> None:
    """启动 HTTP 服务。"""
    server = ThreadingHTTPServer((host, port), GatewayHandler)
    lan_ip = get_lan_hint()
    print("NTP012 Gateway 已启动")
    print(f"本机访问: http://127.0.0.1:{port}")
    print(f"手机访问: http://{lan_ip}:{port}")
    print("如果手机无法访问，请检查 Windows 防火墙和电脑热点。")
    try:
        server.serve_forever()
    finally:
        disconnect_serial()
        server.server_close()


def parse_args(argv: list[str]) -> argparse.Namespace:
    """解析命令行参数。"""
    parser = argparse.ArgumentParser(description="NTP012 485/无线485电脑网关")
    parser.add_argument("--host", default=DEFAULT_HOST, help="HTTP 监听地址，默认 0.0.0.0")
    parser.add_argument("--web-port", type=int, default=DEFAULT_WEB_PORT, help="HTTP 端口，默认 8080")
    parser.add_argument("--port", default="", help="启动后直接连接的 COM 口，例如 COM5")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="串口波特率，默认 115200")
    parser.add_argument("--auto", action="store_true", help="启动后自动扫描并连接 NTP012")
    parser.add_argument("--slave", type=int, default=DEFAULT_SLAVE_ID, help="Modbus 设备地址，默认 1")
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    """程序入口。"""
    args = parse_args(argv)
    if serial is None:
        print("提示：当前 Python 未安装 pyserial，串口功能不可用。")
        print("安装：python -m pip install -r requirements.txt")
    else:
        if args.port:
            try:
                connect_serial(args.port, args.baud)
            except Exception as exc:
                print(f"启动连接失败：{exc}")
        elif args.auto:
            try:
                auto_scan_and_connect(args.baud, args.slave)
            except Exception as exc:
                print(f"自动扫描失败：{exc}")
    run_server(args.host, args.web_port)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
