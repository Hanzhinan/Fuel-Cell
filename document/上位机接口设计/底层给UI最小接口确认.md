# 底层给 UI 最小接口确认

说明：

- 评估路径：`C:\Users\13680\Desktop\Company\NTP012_mini\code\NTP012_ALL\NTP012_Embedded`
- 本文件为只读评估结论；未修改底层 `.c/.h` 代码。
- 若文档与代码不一致，本文件以当前代码为准。
- UI 第一版可以先使用 Mock 数据；本文标出后续真实联调时必须补齐的最小字段。

## 0. 当前代码和文档不一致处

| 项目 | 文档位置 | 当前代码事实 | 结论 |
|---|---|---|---|
| 错误码原始值 | `底层接口确认表.md` 旧表 | `sys_prot.h` 中 `Pile_OV_Error=0x86`、`Pile_UV_Error=0x85`、`Fan_Error=0x8A` 等 | 以 `错误码枚举映射表.md` 和 `sys_prot.h` 为准 |
| Modbus 参数区 | `Modbus参数区读写范围.md` 建议 `0x0100~0x011B` | `ModbusRTU_handle.c` 当前 `0x03` 只读 `0x0000~0x0001`，`0x10` 只写 `0x0000~0x0005` | 参数区规划合理，但当前固件未实现 |
| 设置页目标值写入 | 文档建议 `0x0110/0x0111` | 当前 Modbus 只有 `REG_DCDC_CONTRL=0x0005`，会拆高低字节作为旧调试目标 | 新 UI 不建议把 `0x0005` 当正式目标设置入口 |
| 启动链路细节 | UI 设计有吹扫完成、启动计数、阻塞点 | 当前 `DcStartVolCnt`、吹扫计数等多为静态局部或内部状态，未出口 | 第一版可 Mock 或前端推断，真实诊断需补字段 |

## 1. 实时快照字段确认表

建议总览页轮询周期先按 `1000 ms`，诊断页需要看启动过程时可临时降到 `200~500 ms`。串口 9600 下不要把所有字段拆成很多小请求，优先一次读 `0x04:0x0000~0x002C`。

| UI字段名 | 底层变量或结构体字段 | 单位 | 倍率 | Modbus出口 | CAN出口 | 485调试出口 | 当前是否可直接提供 | 建议轮询周期 | 备注 |
|---|---|---|---|---|---|---|---|---|---|
| systemState | `BAT_realtimeInfo.systemStatus` / `DiagnosticInfo.currentStatus` | enum | 1 | `0x04:0x0011`，旧简化状态在 `0x0000` | `0x18F68801` byte0 | `0x16` 实时包 | 是 | 500~1000ms | UI 建议使用诊断块原始 `SYSTEM_*` |
| previousState | `DiagnosticInfo.lastStatus` | enum | 1 | `0x04:0x0012` / `0x0029` | 未见独立直出 | `0x30` 诊断包 | 是，CAN 除外 | 500~1000ms | CAN 侧可前端缓存上一帧 |
| dcdcState | `StateMachineOutput.dcdcEnable` / `DC_WorkStatus` / `DCDC_Fault_num` | enum/bit | 1 | `0x04:0x002A` | `0x18F68802` byte7 | 部分，`0x16` 有 `DcErrFlag` | 部分 | 500~1000ms | 当前更像运行镜像，不是完整 DCDC 状态枚举 |
| stackVoltage | `DCDC_Voltage_IN` / `BAT_realtimeInfo.OutVoltage` | V | 0.1 | `0x04:0x0005`，冻结帧 `0x001B` | `0x18F68802/03` | `0x16` | 是 | 200~1000ms | 启动诊断建议 200~500ms |
| stackCurrent | `DCDC_Current_IN` / `BAT_realtimeInfo.OutCurrent` | A | 0.1 | `0x04:0x0006`，冻结帧 `0x001C` | `0x18F68802/03` | `0x16` | 是 | 200~1000ms |  |
| dcdcOutputVoltage | `DCDC_Voltage_OUT` / `BAT_realtimeInfo.DcOutVoltage` | V | 0.1 | `0x04:0x0003`，冻结帧 `0x001D` | `0x18F68802/04` | `0x16` | 是 | 200~1000ms |  |
| dcdcOutputCurrent | `DCDC_Current_OUT` / `BAT_realtimeInfo.DcOutCurrent` | A | 0.1 | `0x04:0x0004`，冻结帧 `0x001E` | `0x18F68804` | `0x16` 派生 | 是 | 200~1000ms | 485 实时包里输出电流为代码派生值 |
| stackTemperature | `Pile_Temperature` / `BAT_realtimeInfo.Temperature` | degC | 1 | `0x04:0x0007`，冻结帧 `0x001F` | `0x18F68803` byte7 | `0x16` | 是 | 1000ms |  |
| dcdcTemperature | `DC_Temperature` | degC | 1 | 冻结帧 `0x0020` | `0x18F68802` byte6 | 未见实时直出 | 部分 | 1000ms | 总览第一版可不做 |
| envTemperature | `System_ParaStructure.ENVtemperature` | degC | 1 | 冻结帧 `0x0021` | `0x18F68801` byte2，偏移 +40 | 未见实时直出 | 部分 | 1000ms | 设置/诊断可先 Mock |
| hydrogenPressure | `inH2Pressure` | kPa | Modbus旧口疑似 1，诊断/CAN 0.1 | `0x04:0x0008`，冻结帧 `0x0022` | `0x18F68805` bytes4~5 | `0x16` | 是 | 500~1000ms | 单位倍率需固化；建议统一 0.1kPa |
| bottleHydrogenPressure | `H2Pressure` | kPa | 0.1 | 冻结帧 `0x0023` | `0x18F68805` bytes0~1 | 未见实时直出 | 部分 | 1000ms | UI 第一版可先不显示 |
| hydrogenConcentration | `System_ParaStructure.HydrogenContent` / `BAT_realtimeInfo.H2Concentration` | ppm 或约定浓度 | 1 | 未见实时直出 | `0x18F68801` byte3 | `0x16` | 部分 | 1000ms | 单位需底层确认；可先 Mock |
| fanDuty | `FanDuty` / `FAN_Duty_Data` / `StateMachineOutput.fanDutyPct` | % | 1 | `0x04:0x0009` / `0x0024` | `0x18F68805` byte7 | 未见明确直出 | 是，485 除外 | 1000ms |  |
| inletValveState | `HSD_H2in_Status` / `StateMachineOutput.h2InletValveOn` | bit | 1 | `0x04:0x000B` / `0x0025.bit0` | `0x18F68805` byte6 bit0 | 未见明确直出 | 是，485 除外 | 500~1000ms | 前端可由位图展开 |
| exhaustValveState | `HSD_H2out_Status` / `StateMachineOutput.purgeValveOn` | bit | 1 | `0x04:0x000C` / `0x0025.bit1` | `0x18F68805` byte6 bit1 | 未见明确直出 | 是，485 除外 | 500~1000ms | 前端可由位图展开 |
| targetVoltage | `TargetVoltage` / `StateMachineOutput.dcdcTargetV10x` | V | 0.1 | `0x04:0x002B` 只读镜像 | CAN 参数帧可读写 | 未见直出 | 只读可提供 | 1000ms | Modbus 设置写入口待补 `0x0110` |
| targetCurrent | `TargetCurrent` / `StateMachineOutput.dcdcTargetI10x` | A | 0.1 | `0x04:0x002C` 只读镜像 | CAN 参数帧可读写 | 未见直出 | 只读可提供 | 1000ms | Modbus 设置写入口待补 `0x0111` |
| faultLevel | `sys_data.fault_level` / `DiagnosticInfo.severity` | enum | 1 | `0x04:0x0001` / `0x0016` | 可由错误码推断 | `0x30` | 是 | 500~1000ms | 建议 UI 用 `severity` |
| errorCode | `System_ParaStructure.BugNumber` / `DiagnosticInfo.activeBugNumber` | enum | 1 | `0x04:0x000D` / `0x0013` | `0x18F68801` byte1 | `0x30` | 是 | 500~1000ms | 前端做枚举中文映射 |
| lastErrorCode | `DiagnosticInfo.lastBugNumber` | enum | 1 | `0x04:0x0014` | 未见独立直出 | `0x30` | 是，CAN 除外 | 500~1000ms |  |
| protectSource | `DiagnosticInfo.protectId` | enum | 1 | `0x04:0x0017` | 未见独立直出 | `0x30` | 是，CAN 除外 | 500~1000ms |  |
| dcdcFaultCode | `DCDC_Fault_num` / `DiagnosticInfo.dcdcFaultCode` | enum/raw | 1 | `0x04:0x0015` | `0x18F68802` byte7 或 `0x333` byte7 | `0x30` | 是 | 500~1000ms | 需要前端 DCDC 故障码映射 |
| triggerCount | `DiagnosticInfo.triggerCount` | 次 | 1 | `0x04:0x0018` | 未见独立直出 | `0x30` | 是，CAN 除外 | 1000ms |  |
| outputPower | `DCDC_Voltage_OUT * DCDC_Current_OUT` | W | 前端计算 | 可不传 | CAN 有部分功率字段 | 可不传 | 建议前端计算 | 1000ms | 不需要底层新增 |
| inputPower | `stackVoltage * stackCurrent` | W | 前端计算 | 可不传 | CAN 有部分功率字段 | 可不传 | 建议前端计算 | 1000ms | 不需要底层新增 |
| efficiency | `outputPower / inputPower` | % | 前端计算 | 可不传 | 可不传 | 可不传 | 建议前端计算 | 1000ms | inputPower 为 0 时不显示 |

## 2. 诊断快照字段确认表

| UI字段名 | 底层变量或结构体字段 | 单位或枚举 | 当前是否可直接提供 | 如果不能提供建议从哪里取 | 备注 |
|---|---|---|---|---|---|
| currentStatus | `DiagnosticInfo.currentStatus` | `SYSTEM_*` | 是 |  | Modbus `0x0011`，485 `0x30` |
| lastStatus | `DiagnosticInfo.lastStatus` | `SYSTEM_*` | 是 |  | Modbus `0x0012`，485 `0x30` |
| stateMachineState | `StateMachineOutput.state` | `StateMachineState` | 是 |  | Modbus `0x0026` |
| stateMachineLastState | `StateMachineOutput.lastState` | `StateMachineState` | 是 |  | Modbus `0x0027` |
| startupStep | `StateMachineOutput.state` | enum | 部分 | 建议新增更细启动阶段字段 | 目前只能知道启动中，不能区分吹扫/稳压/DCDC启动 |
| blockReason | 无独立字段 | enum/string | 否 | 先由前端按启动条件矩阵推断 | UI 第一版可 Mock |
| stateStayTimeMs | 无独立字段 | ms | 否 | 建议状态机导出状态进入时间或停留时长 | 前端可用上一帧状态变化时间粗略估算 |
| recentTransition | `currentStatus/lastStatus` | string | 可前端生成 | 前端拼接 | 不需要底层传字符串 |
| startBlowResult | `HydrogenControlStartBlow()` 返回值 | enum | 否 | 建议新增启动吹扫结果/完成标志 | 当前返回值未进入诊断快照 |
| blowCount | `HydrogenControlState.startupToggleCount` | 次 | 否 | 建议新增只读诊断字段 | 该状态在内部上下文中，当前无出口 |
| blowTargetCount | `blowNum` 和换算逻辑 | 次 | 否 | 建议新增只读诊断字段 | 当前 UI 只能 Mock |
| dcStartVoltCount | `DcStartVolCnt` | 次 | 否 | 建议新增只读诊断字段 | 当前为 `System_StatusSW()` 内静态局部变量 |
| dcStartVoltTarget | 硬编码 `21` | 次 | 否 | 建议新增常量出口或文档固化 | 当前代码 `DcStartVolCnt >= 21` |
| dcdcStartCommandSent | `DCDC_Start()` 调用结果 | bool | 否 | 建议新增一次性命令已发送标志 | 当前只能从状态/DCDC输出间接推断 |
| dcdcEnable | `StateMachineOutput.dcdcEnable` | bool | 是 |  | Modbus `0x002A` |
| activeBugNumber | `DiagnosticInfo.activeBugNumber` | error enum | 是 |  | Modbus `0x0013` |
| lastBugNumber | `DiagnosticInfo.lastBugNumber` | error enum | 是 |  | Modbus `0x0014` |
| dcdcFaultCode | `DiagnosticInfo.dcdcFaultCode` | DCDC raw enum | 是 |  | Modbus `0x0015` |
| severity | `DiagnosticInfo.severity` | 0无/1告警/2保护 | 是 |  | Modbus `0x0016` |
| protectId | `DiagnosticInfo.protectId` | 保护来源 enum | 是 |  | Modbus `0x0017` |
| triggerCount | `DiagnosticInfo.triggerCount` | 次 | 是 |  | Modbus `0x0018` |
| eventTickMs | `DiagnosticInfo.tickMs` | ms | 是 |  | Modbus `0x0019~0x001A` |
| freezeSnapshot | `DiagnosticInfo.pileVoltage10x` 等 | 0.1V/0.1A/degC/0.1kPa | 是 |  | Modbus `0x001B~0x0023` |

## 3. 启动条件矩阵确认表

| 条件名称 | 当前值来源 | 阈值来源 | 结果来源 | 是否已有 | 是否需要新增字段 | 备注 |
|---|---|---|---|---|---|---|
| 启动命令已接收 | `System_Start` / Modbus `REG_SYS_CONTROL` | 命令值 `0xAA` 或 CAN bit7 | 当前无独立结果 | 部分 | 建议新增 | UI 可先按命令 ACK + 状态变化推断 |
| 系统处于可启动状态 | `BAT_realtimeInfo.systemStatus` | `SYSTEM_STANDBY` 或 `SYSTEM_STARTUP_FAILURE` | 前端判断 | 是 | 否 | 当前开机命令会置 `System_Start=1` |
| 电堆电压允许 | `DCDC_Voltage_IN` / `stackVoltage` | 代码硬编码 `>12V` | 前端判断 | 当前值已有 | 建议新增阈值出口 | UI 图中 `>12.0V` 与代码一致 |
| 启动吹扫完成 | `HydrogenControlStartBlow()` 返回 `SUCCESS` | `blowNum` 及内部翻转次数 | 当前无出口 | 否 | 是 | 这是诊断页最需要补的字段之一 |
| 启动吹扫计数 | `HydrogenControlState.startupToggleCount` | `blowNum` 换算 | 当前无出口 | 否 | 是 | 内部状态未导出 |
| 电压稳定计数 | `DcStartVolCnt` | `>=21` | 当前无出口 | 否 | 是 | 当前为静态局部变量，UI 只能 Mock |
| DCDC 无故障 | `DCDC_Fault_num` / `dcdcFaultCode` | `0` | 前端判断 | 是 | 否 | Modbus `0x0015` 可用 |
| 过压保护未触发 | `System_ParaStructure.BugNumber` / `protectId` | `PileVoltTHMax[]` 或 UI 设计值 58V | 前端判断 | 部分 | 建议新增当前阈值出口 | 保护阈值当前 CAN/Flash 有，Modbus 设置区未实现 |
| 进氢压力允许 | `inH2Pressure` | `InH2PressureTHMin/Max[]` | 前端判断 | 当前值已有 | 建议新增阈值出口 | 总览/诊断第一版可先只展示压力 |
| 温度允许 | `Pile_Temperature` / `System_ParaStructure.ENVtemperature` | `PileTempTHMax/Min`、`EvnTempTHMax/Min` | 前端判断 | 当前值部分已有 | 建议新增阈值出口 | 设置页保护阈值暂未走 Modbus |
| DCDC 启动命令已发送 | `DCDC_Start()` 调用 | 启动逻辑内部 | 当前无出口 | 否 | 是 | UI 第一版可 Mock，联调建议补 |

## 4. 错误码与保护信息确认表

| UI字段名 | 底层字段或宏 | 原始值 | 中文含义 | 是否需要前端映射 | 备注 |
|---|---|---|---|---|---|
| 当前错误码 | `DiagnosticInfo.activeBugNumber` / `System_ParaStructure.BugNumber` | `0x00` 或 `sys_prot.h` 宏值 | 当前生效故障/告警 | 是 | Modbus `0x0013` 或旧 `0x000D` |
| 最近错误码 | `DiagnosticInfo.lastBugNumber` | `0x00` 或 `sys_prot.h` 宏值 | 最近一次事件错误码 | 是 | Modbus `0x0014` |
| 预警码 | `*_Warning` 宏 | `0x01~0x0D` | DC过温、电堆过流/欠压/过压等预警 | 是 | 当前无独立 warningCode 字段，可按数值范围识别 |
| 保护来源 | `DiagnosticInfo.protectId` / `DiagnosticProtectId` | `0~13`，`20~23` | 保护触发来源 | 是 | Modbus `0x0017` |
| DCDC故障码 | `DiagnosticInfo.dcdcFaultCode` / `DCDC_Fault_num` | DCDC 原始码 | DCDC 模块故障 | 是 | 需要 DCDC 故障码映射表继续细化 |
| 触发次数 | `DiagnosticInfo.triggerCount` | `0~65535` | 上电后诊断事件累计次数 | 否 | Modbus `0x0018` |
| 事件等级 | `DiagnosticInfo.severity` | `0/1/2` | 无事件/告警/保护 | 是 | UI 用于颜色和级别 |
| PILE_OV | `Pile_OV_Error` | `0x86` | 电堆过压保护 | 是 | 以当前 `sys_prot.h` 为准 |
| PILE_UV | `Pile_UV_Error` | `0x85` | 电堆欠压保护 | 是 |  |
| PILE_OC | `Pile_OC_Error` | `0x84` | 电堆过流保护 | 是 |  |
| PILE_OT | `Pile_OT_Error` | `0x87` | 电堆过温保护 | 是 |  |
| PILE_UT | `Pile_UT_Error` | `0x88` | 电堆低温保护 | 是 |  |
| FAN_FAULT | `Fan_Error` | `0x8A` | 风扇故障 | 是 |  |
| INH2_OP | `InH2_OP_Error` | `0x8B` | 进氢过压保护 | 是 |  |
| INH2_UP | `InH2_UP_Error` | `0x8C` | 进氢欠压保护 | 是 |  |
| H2_UP | `H2_UP_Error` | `0x8D` | 氢瓶欠压保护 | 是 |  |
| H2_LEAK | `H2_Leak_Error` | `0x8E` | 氢气泄漏保护 | 是 |  |
| ENV_OT | `Evn_OT_Error` | `0x92` | 环境温度过温保护 | 是 |  |
| ENV_UT | `Evn_UT_Error` | `0x93` | 环境温度低温保护 | 是 |  |

## 5. 设置页参数确认表

结论：`0x0100~0x011B` 作为第一版 Modbus 参数区是合理的，覆盖目标值、工程参数和少量调试参数；但当前底层 Modbus 没有实现该区读写。真实联调前最少要扩展 `0x03` 和 `0x10`。

| UI参数名 | 建议Modbus地址 | 底层变量 | 单位 | 倍率 | 读写权限 | 范围 | 是否支持Flash保存 | 备注 |
|---|---:|---|---|---|---|---|---|---|
| 参数表版本 | `0x0100` | 当前无 | - | 1 | R | 固定版本 | 否，需新增 | 用于前端判断固件是否支持设置页 |
| 参数应用命令 | `0x0101` | 当前无 | enum | 1 | W | `1=应用`，`2=保存Flash` | 否，需新增 | 建议作为唯一应用/保存入口 |
| 参数应用状态 | `0x0102` | 当前无 | enum | 1 | R | 0空闲/1处理中/2成功/3范围错/4状态不允许/5Flash失败 | 否，需新增 | 必须能区分失败原因 |
| 参数校验 | `0x0103` | 当前无 | raw | 1 | R | `0~65535` | 否，需新增 | 可选，但建议有 |
| 目标电压 | `0x0110` | `TargetVoltage` | V | 0.1 | R/W | 建议 `0~80V`，底层最终确认 | 是 | Flash 已保存变量，但 Modbus 地址未实现 |
| 目标电流 | `0x0111` | `TargetCurrent` | A | 0.1 | R/W | 建议 `0~20A`，底层最终确认 | 是 | Flash 已保存变量，但 Modbus 地址未实现 |
| DCDC启动电压 | `0x0112` | `DcDcStartVoltage` | V | 0.1 | R/W | 建议 `0~60V`，底层最终确认 | 是 | 代码启动硬条件另有 `>12V` |
| 电堆目标温度 | `0x0113` | `PileTargetTempterature` | degC | 1 | R/W | 建议 `0~90` | 是 | 变量名原拼写为 `Tempterature` |
| 风扇最小占空比1 | `0x0114` | `FanMinSpeed1` | % | 1 | R/W | `0~100` | 是 |  |
| 风扇最小占空比2 | `0x0115` | `FanMinSpeed2` | % | 1 | R/W | `0~100` | 是 |  |
| 风扇最小占空比3 | `0x0116` | `FanMinSpeed3` | % | 1 | R/W | `0~100` | 是 |  |
| 测试目标电压 | `0x0117` | `TestTargetVoltage` | V | 0.1 | R/W | 调试限定 | 否 | 普通设置页建议隐藏 |
| 测试目标电流 | `0x0118` | `TestTargetCurrent` | A | 0.1 | R/W | 调试限定 | 否 | 普通设置页建议隐藏 |
| 测试风扇占空比 | `0x0119` | `TestFanSpeed` | % | 1 | R/W | `0~100` | 否 | CAN 写入时已有 `>100` 限制 |
| 测试吹扫间隔 | `0x011A` | `TestBlowInterval` | s | 1 | R/W | 底层确认 | 否 | 代码换算 `*1000ms` |
| 测试吹扫时长 | `0x011B` | `TestBlowTime` | 100ms | 1 | R/W | 底层确认 | 否 | 代码换算 `*100ms` |

可以先不做、不影响 UI 第一版的设置项：

- 保护阈值全量读写：UI 可以先展示为 Mock 或只读占位。
- 传感器校准：风险高，第一版不建议开放。
- OTA 数据块写入：独立升级流程，不放入普通设置页。
- 云端/4G 参数：第一版作为预留表单即可。

## 6. 控制命令确认表

| UI命令 | 当前Modbus是否支持 | 当前CAN是否支持 | 当前485调试是否支持 | ACK是否明确 | 失败原因能否区分 | 备注 |
|---|---|---|---|---|---|---|
| 开机 | 是，`0x10` 写 `REG_SYS_CONTROL=0xAA` | 是，`0x18F68001` 控制 bit | 未见普通开机命令 | Modbus 有写回显，CAN 有 `0x18F680FF` | 不能区分启动条件失败 | 建议前端写后轮询状态/诊断 |
| 关机 | 是，`0x55` | 是，控制 bit 清除 | 未见普通关机命令 | 有基础 ACK | 不能区分原因 |  |
| 复位 | 是，`0x66` | 未见独立复位命令 | 未见独立复位命令 | Modbus 有写回显 | 不能区分故障未解除 | 当前 Modbus 复位实现会置 `System_Start=1`，需实机确认语义 |
| 急停 | 是，`0xCC` | 未见独立急停，CAN 控制可停机 | 未见独立急停 | Modbus 有写回显 | 不能区分原因 | UI 必须二次确认 |
| 应用目标电压电流 | 当前不支持正式参数区；旧 `0x0005` 为 DCDC 调试控制 | 支持，`0x18F68004/05` 写目标参数 | 未见 | CAN 有基础 ACK | 范围/状态原因不清晰 | 建议补 `0x0110/0x0111 + 0x0101` |
| 保存参数 | 当前不支持 | CAN 多帧参数收齐后 `flash_helper_update()` | 485 `0x1E` 仅清累计量并保存，不是保存配置 | CAN ACK 是帧级，不是保存结果级 | 不能明确区分 Flash 失败 | 建议补 `PARAM_APPLY_STATUS` |
| 读取配置 | 当前 `0x03` 只读 `0x0000~0x0001` | 支持参数回传，`CAN_ParaReturn()` | `0x15` 设备信息，不是配置 | CAN 可回传参数帧 | 不涉及失败细分 | Modbus 需扩展读 `0x0100~0x011B` |
| OTA查询 | Modbus 未见 | 未见 | `0x17` 有进入/复位相关逻辑，但不是完整查询 | 不明确 | 不能区分 | UI 第一版可 Mock，只展示当前版本 |

## 7. 通信性能约束表

| 链路 | 建议轮询周期 | 单次最大寄存器数量 | 超时时间 | 是否建议分包 | 风险 |
|---|---|---|---|---|---|
| 串口转485 / Modbus RTU | 总览 1000ms，诊断 200~500ms，设置按需 | 当前输入寄存器最大 `45` 个，即 `0x0000~0x002C` | 前端建议 300~1000ms；底层 UART 发送超时 200ms | 是，运行快照和设置参数分包 | 9600 波特率下高频多请求会卡 UI；`0x03` 参数区当前未实现 |
| CAN | 100~500ms 级别可行，UI 刷新仍建议 500~1000ms | 每帧 8 字节，按现有 ID 分帧 | 前端/上位机建议 50~200ms 帧超时 | 必然分帧 | 当前 ACK 多为帧级 ACK，缺少参数保存结果语义 |
| 未来4G串口模块 | 2000~5000ms，告警可事件上报 | 取决于模块协议，建议小包 JSON/二进制快照 | 3000~10000ms | 是 | 延迟和丢包明显，不适合依赖高频轮询；日志应前端/云端缓存 |

## 8. 前端计算、Mock 和暂缓字段

建议由前端计算，不需要底层传：

- `outputPower = dcdcOutputVoltage * dcdcOutputCurrent`
- `inputPower = stackVoltage * stackCurrent`
- `efficiency = outputPower / inputPower`
- 曲线序列、最大值、均值、波动率
- 最近状态跳转字符串
- 错误码/保护来源中文文案和颜色
- 通信响应时间、CRC 错误次数、超时次数、丢包率
- 简易日志和事件时间线

当前只能 Mock，真实底层暂时没有：

- `blockReason`
- `stateStayTimeMs`
- `startBlowResult`
- `blowCount`
- `blowTargetCount`
- `dcStartVoltCount`
- `dcStartVoltTarget`
- `dcdcStartCommandSent`
- OTA 查询结果和升级状态
- 4G 云端接入状态、Token、上报周期真实链路状态
- 底层历史冻结帧列表

可以先不做，不影响 UI 第一版：

- 底层 Flash 历史冻结帧环形队列
- 保护阈值全量 Modbus 读写
- OTA 数据块写入
- 传感器校准和工程权限管理
- 4G 云端真实通信

## 9. 底层最小补充清单

按真实联调优先级排序：

1. 扩展 Modbus `0x03`，允许读取 `0x0100~0x011B` 参数区。
2. 扩展 Modbus `0x10`，允许写入 `0x0101` 和 `0x0110~0x011B`。
3. 增加 `PARAM_TABLE_VERSION`、`PARAM_APPLY_STATUS`，至少区分成功、范围错误、状态不允许、Flash 失败。
4. 增加启动诊断最小字段：`blockReason`、`startBlowDone`、`blowCount`、`blowTargetCount`、`dcStartVoltCount`、`dcStartVoltTarget`、`dcdcStartCommandSent`。
5. 固化单位倍率：压力统一建议 `0.1kPa`，氢浓度明确 ppm/%LEL，温度是否偏移只在 CAN 协议层处理。
6. 为 DCDC 故障码补一张前端可用映射表，避免 UI 只显示裸数字。
7. 若日志需要掉电追溯，再补最近 `10~20` 条故障冻结帧；第一版可先由前端轮询生成日志。
8. OTA 第一版只保留版本展示和入口；真实升级前再定义 OTA 查询、进入、分包写入、完成校验命令。
