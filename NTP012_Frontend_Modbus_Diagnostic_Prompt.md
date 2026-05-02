# 给网页前端 AI 的改造提示词：Modbus 诊断字段显示

你现在负责修改网页上位机前端代码，不要修改嵌入式代码。

## 必读背景

1. 先阅读：`E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\PROJECT_DOC.md`
2. 前端工程路径：`E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend`
3. 当前前端使用 Web Serial API 通过串口转 485 与下位机通信。
4. 当前通信协议是 Modbus RTU，不要恢复或新增 `AA 55` 自定义协议。
5. 当前主要页面在：`src\views\screen\index.vue`
6. 当前已有请求帧：`01 04 00 00 00 0F B0 0E`，含义是读取输入寄存器 `0x0000~0x000E` 共 15 个寄存器。

## 改造目标

在现有页面上增加“诊断详情”显示区，把嵌入式新增的 Modbus 输入寄存器 `0x0010~0x002C` 读出来并展示。

保留现有 15 个寄存器的显示逻辑，不要破坏当前电压、电流、温度、压力等原有界面。

## 推荐实现方式

推荐新增第二个周期读请求，而不是直接替换原有请求。

原有请求保持不变：

```text
01 04 00 00 00 0F B0 0E
```

新增诊断请求：

```text
01 04 00 10 00 1D 31 C6
```

说明：

- 从站地址：`0x01`
- 功能码：`0x04`
- 起始地址：`0x0010`
- 寄存器数量：`0x001D`，即 29 个寄存器
- CRC：`31 C6`，Modbus RTU 低字节在前
- 正常响应的数据字节数应为 `0x3A`，即 58 字节

解析时请按“请求上下文”或“响应字节数”区分普通数据响应和诊断数据响应，避免把诊断响应误喂给原有 15 寄存器解析函数。

## 诊断寄存器表

所有寄存器均为 Modbus 输入寄存器，功能码 `0x04`，单寄存器 16 bit，大端解析。

| 地址 | 字段名建议 | 类型 | 显示/换算 | 含义 |
|---|---|---|---|---|
| `0x0010` | `diagVersion` | `uint16` | 原值 | 诊断寄存器表版本，当前为 1 |
| `0x0011` | `currentStatus` | `uint16` | 映射文本 | 当前旧 `SYSTEM_*` 状态 |
| `0x0012` | `lastStatus` | `uint16` | 映射文本 | 上一次旧 `SYSTEM_*` 状态 |
| `0x0013` | `activeBugNumber` | `uint16` | 原值 | 当前正在生效的错误码 |
| `0x0014` | `lastBugNumber` | `uint16` | 原值 | 最近一次事件记录的错误码 |
| `0x0015` | `dcdcFaultCode` | `uint16` | 原值 | DCDC 当前故障码 |
| `0x0016` | `severity` | `uint16` | `0=无事件，1=告警，2=保护` | 最近一次诊断事件等级 |
| `0x0017` | `protectId` | `uint16` | 映射文本 | 最近一次保护来源 |
| `0x0018` | `triggerCount` | `uint16` | 原值 | 上电后诊断事件累计次数 |
| `0x0019` | `tickHigh` | `uint16` | 与 `tickLow` 拼接 | 最近一次事件时间戳高 16 位 |
| `0x001A` | `tickLow` | `uint16` | `((high << 16) + low) ms` | 最近一次事件时间戳低 16 位 |
| `0x001B` | `pileVoltage` | `uint16` | `/10 V` | 事件快照电堆输入电压 |
| `0x001C` | `pileCurrent` | `uint16` | `/10 A` | 事件快照电堆输入电流 |
| `0x001D` | `dcVoltage` | `uint16` | `/10 V` | 事件快照 DCDC 输出电压 |
| `0x001E` | `dcCurrent` | `uint16` | `/10 A` | 事件快照 DCDC 输出电流 |
| `0x001F` | `pileTemp` | `int16` | `℃` | 事件快照电堆温度 |
| `0x0020` | `dcTemp` | `int16` | `℃` | 事件快照 DCDC 温度 |
| `0x0021` | `envTemp` | `int16` | `℃` | 事件快照环境温度 |
| `0x0022` | `inH2Pressure` | `uint16` | `/10 kPa` | 事件快照进氢压力 |
| `0x0023` | `bottleH2Pressure` | `uint16` | `/10 kPa` | 事件快照氢瓶压力 |
| `0x0024` | `fanDutyPct` | `uint16` | `%` | 当前跟跑镜像风扇占空比 |
| `0x0025` | `valveStatusBits` | `uint16` | 位解析 | bit0=进氢阀，bit1=排氢/吹扫阀 |
| `0x0026` | `stateMachineState` | `uint16` | 映射文本 | 新状态机跟跑状态 |
| `0x0027` | `stateMachineLastState` | `uint16` | 映射文本 | 新状态机上一次跟跑状态 |
| `0x0028` | `legacyStatus` | `uint16` | 映射文本 | 旧 `SYSTEM_*` 当前状态镜像 |
| `0x0029` | `legacyLastStatus` | `uint16` | 映射文本 | 旧 `SYSTEM_*` 上一次状态镜像 |
| `0x002A` | `dcdcEnable` | `uint16` | `0=未使能，1=使能` | DCDC 运行阶段镜像 |
| `0x002B` | `dcdcTargetVoltage` | `uint16` | `/10 V` | DCDC 目标输出电压 |
| `0x002C` | `dcdcTargetCurrent` | `uint16` | `/10 A` | DCDC 目标限流值 |

## 状态文本映射

新状态机状态 `stateMachineState/stateMachineLastState`：

```js
const stateMachineStateMap = {
  0: '自检',
  1: '待机',
  2: '启动',
  3: '运行',
  4: '告警',
  5: '停机',
  6: '故障停机',
  7: '测试'
}
```

旧 `SYSTEM_*` 状态 `currentStatus/lastStatus/legacyStatus/legacyLastStatus`：

```js
const legacySystemStatusMap = {
  0: '待机',
  1: '自检中',
  2: '启动中',
  3: '运行中',
  4: '停机中',
  5: '已停机',
  11: '保护停机',
  12: '严重保护停机',
  15: '告警',
  17: '启动失败',
  100: '测试'
}
```

保护来源 `protectId`：

```js
const protectIdMap = {
  0: '无保护来源',
  1: '电堆过压',
  2: '电堆欠压',
  3: '电堆过流',
  4: '电堆过温',
  5: '电堆低温',
  6: '进氢压力过高',
  7: '进氢压力过低',
  8: '氢瓶压力过低',
  9: '氢气泄漏',
  10: 'DCDC 过温',
  11: '环境过温',
  12: '环境低温',
  13: 'DCDC 故障',
  20: '自检电堆温度异常',
  21: '自检进氢压力异常',
  22: '自检氢瓶压力异常',
  23: '自检环境温度异常'
}
```

## 解析注意事项

1. Modbus 响应寄存器数据是大端：每个寄存器 `highByte << 8 | lowByte`。
2. `int16` 温度字段需要做有符号转换：如果原值 `>= 0x8000`，显示为 `value - 0x10000`。
3. 事件时间戳按无符号 32 位拼接：`tickMs = tickHigh * 65536 + tickLow`。
4. `valveStatusBits` 中 `bit0` 为进氢阀，`bit1` 为排氢/吹扫阀。
5. 诊断区是只读显示，不要新增任何自动控制命令。
6. 不要在前端自动发送启动、停机、开阀、DCDC 使能等写寄存器命令。

## UI 建议

新增一个“诊断详情”卡片或折叠面板，建议至少显示：

- 当前状态、上一次状态
- 当前错误码、最近错误码、DCDC 故障码
- 事件等级、保护来源、触发次数
- 最近事件时间戳
- 事件快照：电堆电压/电流、DCDC 输出电压/电流、电堆温度、DCDC 温度、环境温度、进氢压力、氢瓶压力
- 当前跟跑镜像：风扇占空比、进氢阀状态、排氢/吹扫阀状态、DCDC 是否使能

## 验证要求

1. `npm run build` 能通过。
2. 不连接板子时页面不崩溃，诊断区显示 `--` 或“未连接”。
3. 连接板子后，原有 15 寄存器数据显示不受影响。
4. 连接板子后，新增诊断请求能收到 `01 04 3A ... CRC` 形式响应。
5. 触发或模拟错误码后，`activeBugNumber/lastBugNumber/protectId/severity/triggerCount` 能在页面变化。
6. 前端只做显示，不主动控制氢阀、DCDC 或启动停机流程。
