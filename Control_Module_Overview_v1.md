# Control 模块说明 (v1)

## 1. 当前新增的 5 个 `.c` 文件

当前新增并挂进 Keil 工程的 5 个源文件位于:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\control_diagnostic.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\debug_protocol.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\control_state_machine.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\temperature_control.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\hydrogen_control.c`

它们目前的定位不是“替换全部旧控制逻辑”，而是先把重构骨架搭起来。

### 1.1 `control_diagnostic.c`

作用:

- 记录当前状态、上一次状态
- 记录最后一次错误码、保护来源、事件等级
- 在保护或故障触发时抓取现场快照
- 给网页调试接口提供统一诊断数据

对应头文件:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\control_diagnostic.h`

### 1.2 `debug_protocol.c`

作用:

- 把 `control_diagnostic.c` 提供的诊断快照打包成一帧网页上位机可读的载荷
- 当前走的是已有自定义串口转 485 协议
- 不依赖 CAN
- 不依赖 Modbus

对应头文件:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\debug_protocol.h`

### 1.3 `control_state_machine.c`

作用:

- 先定义“新状态机”的输入、输出、上下文和状态边界
- 当前已接入 `main.c` 的 `while(1)` 主循环
- `StateMachineStep10ms()` 内部按 10ms 节拍调用旧 `System_StatusSW()`
- 当前仍不接管执行器，执行器动作仍由旧 `System_StatusSW()` 内部逻辑完成
- 跟跑层只负责固定周期入口、状态镜像、输出镜像和诊断同步

对应头文件:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\control_state_machine.h`

### 1.4 `temperature_control.c`

作用:

- 把旧 `sys_ctrl.c` 中的温控逻辑抽到独立模块
- 严格保留旧 `temp_pid_Init()`、`temp_control()`、`limit_duty()` 的控制行为
- 当前采用轻量封装
- 结构体只保存运行态数据，接口使用普通函数，内部辅助函数保留为 `static`

对应头文件:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\temperature_control.h`

### 1.5 `hydrogen_control.c`

作用:

- 把旧 `sys_ctrl.c` 中的供氢/吹扫逻辑抽到独立模块
- 严格保留旧 `startBlow()`、`shutBlow()`、`gpio_control_process()`、`Test_gpio_control_process()` 的控制行为
- 当前采用轻量封装
- 结构体只保存运行态数据，接口使用普通函数，内部辅助函数保留为 `static`

对应头文件:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\hydrogen_control.h`

## 2. 每个文件里的函数

### 2.1 `control_diagnostic.c`

#### 对外函数

`DiagnosticInit()`

- 功能: 初始化诊断缓存
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c` 里的初始化路径

`DiagnosticSyncStatus()`

- 功能: 同步当前状态与上一次状态
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

`DiagnosticRecordEvent()`

- 功能: 记录一次告警或保护事件，并抓取触发瞬间的现场量
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_prot.c`

`DiagnosticGetInfo()`

- 功能: 读取一份诊断快照副本
- 当前调用点:
  `debug_protocol.c`

#### 文件内静态函数

`DiagnosticConvertFloat10x()`

- 功能: 把浮点量缩放成协议用的 `0.1` 单位整数

`DiagnosticCaptureSnapshot()`

- 功能: 抓取当前时刻的电压、电流、温度、压力等现场数据

### 2.2 `debug_protocol.c`

#### 对外函数

`DebugBuildDiagnosticPayload()`

- 功能: 把诊断快照打包成固定长度调试载荷
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\ecu_handle.c`

#### 文件内静态函数

`DebugPutU16()`

- 功能: 写入 16 位无符号数

`DebugPutI16()`

- 功能: 写入 16 位有符号数

`DebugPutU32()`

- 功能: 写入 32 位无符号数

### 2.3 `control_state_machine.c`

#### 对外函数

`StateMachineInit()`

- 功能: 初始化纯状态机模型上下文
- 当前调用点:
  `control_state_machine.c` 内部的 `StateMachineRuntimeInit()`

`StateMachineModelStep10ms()`

- 功能: 纯模型 10ms 步进，当前只镜像旧状态，不下发硬件动作
- 当前调用点:
  `control_state_machine.c` 内部的 `StateMachineStep10ms()`

`StateMachineRuntimeInit()`

- 功能: 初始化 10ms 跟跑运行态
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\main.c`

`StateMachineStep10ms()`

- 功能: while(1) 中持续调用，内部每 10ms 执行一次旧 `System_StatusSW()`
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\main.c`

`StateMachineGetOutput()`

- 功能: 获取最近一次跟跑输出镜像，方便调试或后续网页接口扩展

#### 文件内静态函数

`StateMachineGetElapsedMs()`

- 功能: 计算兼容 `HAL_GetTick()` 回绕的时间差

`StateMachineConvertFloat10x()`

- 功能: 把电压、电流等浮点量转换为 `0.1` 单位整数

`StateMachineMapLegacyStatus()`

- 功能: 把旧 `SYSTEM_*` 状态映射为新状态机镜像状态

`StateMachineIsProtectStatus()`

- 功能: 判断旧状态是否属于保护/故障停机路径

`StateMachineIsDcdcRunStatus()`

- 功能: 判断旧状态是否属于 DCDC 可能运行的阶段

`StateMachineSetState()`

- 功能: 处理状态切换，并保留上一状态

`StateMachineCaptureInput()`

- 功能: 采集旧控制全局量，形成输入快照

`StateMachineCaptureOutput()`

- 功能: 采集旧执行器状态，形成输出镜像

`StateMachineSyncLegacyStatus()`

- 功能: 按旧 `System_StatusSW()` 的真实结果刷新新状态镜像

### 2.4 `temperature_control.c`

#### 对外函数

`TemperatureControlInit()`

- 功能: 初始化温控运行态，恢复旧 `temp_pid_Init()` 的初始行为
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

`TemperatureControlStep()`

- 功能: 执行一次温控步进，恢复旧 `temp_control()` 的控制行为
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

#### 文件内静态函数

`TemperatureControlLimitDuty()`

- 功能: 复刻旧 `limit_duty()`，按输入/输出电流做风扇占空比托底并最终限幅

`TemperatureControlGetElapsedMs()`

- 功能: 计算兼容 `HAL_GetTick()` 回绕的时间差

### 2.5 `hydrogen_control.c`

#### 对外函数

`HydrogenControlInit()`

- 功能: 初始化氢控/吹扫运行态，恢复旧静态局部变量的初始状态
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

`HydrogenControlStartBlow()`

- 功能: 执行一次启动吹扫，恢复旧 `startBlow()` 的控制行为
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

`HydrogenControlProcess()`

- 功能: 执行一次运行阶段吹扫调度，恢复旧 `gpio_control_process()` 的控制行为
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

`HydrogenControlShutBlow()`

- 功能: 执行一次停机吹扫调度，恢复旧 `shutBlow()` 的控制行为
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

`HydrogenControlTestProcess()`

- 功能: 执行一次测试模式吹扫调度，恢复旧 `Test_gpio_control_process()` 的控制行为
- 当前调用点:
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`

#### 文件内静态函数

`HydrogenControlGetElapsedMs()`

- 功能: 计算兼容 `HAL_GetTick()` 回绕的时间差

`HydrogenControlGetCycleParams()`

- 功能: 按输入电流和旧吹扫参数表选择本轮吹扫开关周期

`HydrogenControlSetValveState()`

- 功能: 统一下发氢气输出阀状态，并同步模块内部阀门状态

## 3. 当前调用关系

```mermaid
flowchart TD
    A["main.c while(1)"] --> B["ADC_Process_ALLData()"]
    B --> K["StateMachineStep10ms()"]
    K --> C["System_StatusSW()"]
    C --> D["DiagnosticSyncStatus()"]
    C --> E["DiagnosticRecordEvent()"]
    C --> T["TemperatureControlInit()/Step()"]
    C --> H2["HydrogenControlStart/Process/Shut/Test()"]
    K --> M["StateMachineModelStep10ms()"]
    M --> N["State/output mirror"]
    F["sys_prot.c"] --> E
    G["ecu_handle.c case 0x30"] --> H["DebugBuildDiagnosticPayload()"]
    H --> I["DiagnosticGetInfo()"]
    I --> J["诊断快照缓存"]
```

## 4. 当前网页调试接口的数据流

```mermaid
flowchart LR
    A["保护/故障触发"] --> B["DiagnosticRecordEvent()"]
    B --> C["冻结现场快照"]
    C --> D["DiagnosticGetInfo()"]
    D --> E["DebugBuildDiagnosticPayload()"]
    E --> F["ecu_handle.c 自定义 485 响应"]
    F --> G["网页上位机显示"]
```

## 5. 现在放到 `while(1)` 里怎么做

### 5.1 当前工程真实主循环

现在 `main.c` 里的主循环是:

```c
while (1)
{
    ADC_Process_ALLData();
    StateMachineStep10ms();

    update_system_data();
    HyBMS_Simple_Callback();
}
```

位置:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\main.c`

### 5.2 现阶段最稳的接法

当前已经采用“跟跑封装模式”。

关键边界:

- `main.c` 不再直接调用 `System_StatusSW()`
- `main.c` 调用 `StateMachineStep10ms()`
- `StateMachineStep10ms()` 内部每 10ms 调一次旧 `System_StatusSW()`
- 旧 `System_StatusSW()` 仍然真正控制风扇、阀门、DCDC
- 新状态机只镜像状态和输出，不直接下发执行器动作

### 5.3 推荐接法

#### 第一步，初始化

在系统初始化完成后调用一次:

```c
StateMachineRuntimeInit();
```

#### 第二步，在 `while(1)` 里持续调度

当前工程已改成:

```c
while (1)
{
    ADC_Process_ALLData();
    StateMachineStep10ms();

    update_system_data();
    HyBMS_Simple_Callback();
}
```

### 5.4 这一阶段的目标

这个阶段不是让新状态机真正控制硬件，而是:

- 先固定 `10ms step()` 调度框架
- 先确认状态边界和输入输出结构体合理
- 先让新状态机包住旧 `System_StatusSW()` 跟跑
- 先观察它和旧状态机是否一致

### 5.5 等什么时候才能替换旧逻辑

温控和吹扫调度已经搬进 `Control` 目录，但只有下面这些逻辑继续收敛后，才能考虑用新状态机接管:

- 启停状态跳转
- 供氢入口阀状态入口动作
- DCDC 使能/停机联动
- 保护后关机流程

## 6. 温控、氢控现在抽出来了吗

答案:

- 温控: **已经抽出来了**
- 氢控/吹扫: **已经抽出来了**

### 6.1 温控逻辑现在还在哪里

已经抽到:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\temperature_control.c`

当前对外函数:

- `TemperatureControlInit()`
- `TemperatureControlStep()`

运行态结构体:

- `TemperatureControlState`

`sys_ctrl.c` 当前只保留:

- `static TemperatureControlState gTemperatureControlState;`
- 对 `TemperatureControlInit()` / `TemperatureControlStep()` 的调用

温控模块现在仍然直接控制:

- `PWM_SETState(PWM_FAN_ctrl1, ...)`

### 6.2 氢控/吹扫逻辑现在还在哪里

已经抽到:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\hydrogen_control.c`

当前对外函数:

- `HydrogenControlInit()`
- `HydrogenControlStartBlow()`
- `HydrogenControlProcess()`
- `HydrogenControlShutBlow()`
- `HydrogenControlTestProcess()`

运行态结构体:

- `HydrogenControlState`

`sys_ctrl.c` 当前只保留:

- `static HydrogenControlState gHydrogenControlState;`
- 对 `HydrogenControlInit()` / `HydrogenControlStartBlow()` / `HydrogenControlProcess()` / `HydrogenControlShutBlow()` / `HydrogenControlTestProcess()` 的调用

氢控模块现在仍然直接控制:

- `HSD_H2out_ctrl_ENABLE / DISABLE`

说明:

- `HSD_H2in_ctrl_ENABLE / DISABLE` 仍留在 `System_StatusSW()` 的状态入口处，没有一起搬入氢控模块。
- 这一步只抽离吹扫/氢气输出阀调度，避免一次性改动启动状态机边界。

### 6.3 `Control` 目录里现在放了什么

当前放了五类内容:

- 诊断缓存
- 网页调试接口打包
- 状态机骨架
- 温控模块
- 氢控/吹扫模块

## 7. 按计划，现在已经干了什么

### 7.1 已完成

- 新建了 `Core\Control` 目录
- 新建并接入了 5 个控制相关模块
- 把最后一次状态、当前状态、错误码、保护来源、事件等级、现场快照暴露出来
- 在 `sys_ctrl.c`、`sys_prot.c` 里接上了诊断事件记录
- 在 `ecu_handle.c` 里加了网页调试命令 `0x30`
- Keil 工程已能打开，分组已加入
- 新增控制文件已转成 `GB2312`，避免 Keil 中文乱码
- 状态机 `step()` 骨架已经搭好，但还没正式接管硬件
- `StateMachineStep10ms()` 已接入 `main.c while(1)`，当前以 10ms 壳跟跑旧 `System_StatusSW()`
- 温控已按轻量封装完成抽离，当前接口是
  `TemperatureControlState + TemperatureControlInit() + TemperatureControlStep()`
- 温控已严格保留旧版“温度 PID + 电流托底限幅”的控制逻辑
- 氢控/吹扫已按轻量封装完成抽离，当前接口是
  `HydrogenControlState + HydrogenControlInit()/HydrogenControlStartBlow()/HydrogenControlProcess()/HydrogenControlShutBlow()/HydrogenControlTestProcess()`
- 氢控/吹扫已严格保留旧版启动吹扫、运行吹扫、停机吹扫、测试吹扫逻辑

### 7.2 还没完成

- 没有重写旧 `System_StatusSW()` 内部状态跳转
- 没有让新状态机直接接管执行器输出
- 没有把 `HSD_H2in_ctrl_ENABLE / DISABLE` 的状态入口动作搬进 `hydrogen_control.c`
- 没有动 DCDC 核心控制代码

## 8. 下一步该做什么

建议按下面顺序走。

### 第一步，再收敛状态机

到那时再让:

- `StateMachineStep10ms()`

真正调用:

- 风扇控制输出
- 供氢/吹扫调度输出
- 启停状态切换

### 第二步，最后再碰 DCDC

这个顺序符合你前面定的原则:

- DCDC 最后动
- 先把嵌入式跑稳
- 先把报错接口和状态边界理顺
