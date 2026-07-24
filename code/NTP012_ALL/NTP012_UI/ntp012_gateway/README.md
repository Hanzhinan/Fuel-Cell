# NTP012 电脑网关

## 作用

这个工具运行在电脑上，把 USB-485 或无线 485 透明串口转换成网页接口。

当前第一版只做：

1. 自动扫描 COM 口并用 Modbus RTU 探测匹配 NTP012。
2. 手动指定 COM 口连接。
3. 网页显示串口连接状态和收发日志。
4. 支持 HEX / 文本透传发送。
5. 提供手机简版实时快照：系统电压/电流/功率、电堆电压/电流/功率、当前错误码。
6. 提供手机简版控制：开机、关机。

## 运行

先安装依赖：

```powershell
cd E:\NTP012_mini\tools\ntp012_gateway
python -m pip install -r requirements.txt
```

启动网关：

```powershell
python ntp012_gateway.py
```

指定串口启动：

```powershell
python ntp012_gateway.py --port COM5 --baud 115200
```

启动后电脑本机访问：

```text
http://127.0.0.1:8080
```

电脑开热点后，手机访问电脑热点 IP，例如：

```text
http://192.168.137.1:8080
```

## UI 手机端边界

手机端网页不直接访问串口，只访问电脑网关 HTTP 接口。

当前可用接口：

```text
GET  /api/status      读取网关状态
GET  /api/ports       读取 COM 口列表
GET  /api/logs        读取收发日志
GET  /api/snapshot    读取手机简版实时快照
POST /api/scan        自动扫描并连接
POST /api/connect     手动连接 COM
POST /api/disconnect  断开串口
POST /api/send        透传发送 HEX 或文本
POST /api/control     开机、关机
```

### GET /api/snapshot

网关通过 Modbus RTU 0x04 读取底层输入寄存器，并返回：

```json
{
  "ok": true,
  "snapshot": {
    "system_status_code": 0,
    "system_voltage_v": 0.0,
    "system_current_a": 0.0,
    "system_power_w": 0.0,
    "stack_voltage_v": 0.0,
    "stack_current_a": 0.0,
    "stack_power_w": 0.0,
    "current_fault_code": 0,
    "active_fault_bits": 0,
    "active_fault_bits_low": 0,
    "active_fault_bits_high": 0
  }
}
```

说明：

1. `system_power_w = system_voltage_v * system_current_a`，由网关计算。
2. `stack_power_w = stack_voltage_v * stack_current_a`，由网关计算。
3. 当前错误码仍透传底层 `current_fault_code`。
4. 多故障显示建议优先用 `active_fault_bits`。

### POST /api/control

请求体：

```json
{"cmd":"start"}
```

或：

```json
{"cmd":"stop"}
```

网关通过 Modbus RTU 0x10 写控制寄存器：

```text
start -> 0x0000 = 0x00AA
stop  -> 0x0000 = 0x0055
```

合法 ACK 仍按底层现有语义返回：

```text
01 10 00 00 00 01 CRC_LO CRC_HI
```

后续移动端 UI 如需设置目标电压/输入电流，再增加独立接口。

## 注意

1. 485/无线 485 必须是透明串口，电脑能识别成 COM 口。
2. 485 总线上只允许电脑网关作为主站，避免多个主站抢总线。
3. 手机访问需要电脑防火墙允许 8080 端口。
4. 第一版不做公网访问，只建议局域网或电脑热点使用。
