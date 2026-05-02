# Code Worker Summary

最后更新：2026-04-20

## 本轮补充
- 本轮按用户要求先阅读了前端项目文档：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\PROJECT_DOC.md`
- 已学习前端主通讯路径：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\index.vue`
  当前网页通过 Web Serial API 周期发送 Modbus RTU 请求：
  `01 04 00 00 00 0F B0 0E`
  并只解析设备地址 `0x01`、功能码 `0x04`、30 字节数据区的 15 个输入寄存器。
- 已确认当前前端没有解析自定义 `0x30` 诊断快照，也没有发送 `AA 55 ... 0x30 ...` 这种自定义协议帧。
- 已确认当前嵌入式 UART 接收中断实际走的是：
  `SerialProtocol_Simple_ProcessByte()`
  也就是 Modbus RTU 路径；
  `SerialProtocol_ProcessByte()` 自定义 `AA 55` 协议路径当前在 `dcConfig.c` 中被 `#if 0` 注释。
- 已记录用户确认：
  当前真正的 DCDC 控制逻辑在
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.c`
  其中 `DCDC_Control_ISR()` 由 TIM5 中断调用；
  `DCDC_Control()` 属于历史遗留接口，后续重构不能把它当作当前真实 DCDC 主控制逻辑。
- 本轮已完成 `StateMachineStep10ms()` 跟跑封装，这是本次关键开发动作。
- `main.c` 主循环已从直接调用 `System_StatusSW()` 改为调用 `StateMachineStep10ms()`。
- `StateMachineStep10ms()` 内部按 10ms 节拍调用旧 `System_StatusSW()`，旧状态机仍然是唯一执行器主控，当前不直接接管风扇、阀门、DCDC。
- `control_state_machine.c` 已新增运行态初始化、旧状态映射、输入快照、输出镜像和 `StateMachineGetOutput()`，便于后续调试或网页字段扩展。
- 本轮已验证：
  `control_state_machine.c` 通过 `arm-none-eabi-gcc -fsyntax-only`；
  `main.c` 通过 `arm-none-eabi-gcc -fsyntax-only`；
  相关 C 文件已回写为 `GB2312/936`，中文注释按 936 解码正常。
- 已同步并确认本线程后续所有 C / H 代码任务同时遵守以下 3 份约束：
  `C:\Users\qianjin.chen\.codex\skills\embedded-c-constraints\SKILL.md`
  `C:\Users\qianjin.chen\.codex\skills\karpathy-guidelines\SKILL.md`
  `E:\CMS\CMS_AGENT\prompts\thread-output-standard.md`
- 本轮已完成温控模块轻量化改造，是本次关键开发动作。
- 本轮重点是把温控从“单例对象 + 函数指针 + Getter”收回到“运行态结构体 + 普通 Init/Step 函数”的轻量封装，同时保持旧版控制逻辑不变。
- 已补充核查结论：
  当前抽离后的温控里涉及 `DCDC_Current_IN / DCDC_Current_OUT` 的占空比限幅，不是本轮擅自新增的控制变量，而是旧版 `limit_duty()` 的原有行为。
- 已补充证据：
  通过反汇编
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\MDK-ARM\AUI\sys_ctrl.o`
  已确认旧版 `limit_duty()` 原本就包含以下阈值：
  `DCDC_Current_IN > 14.0A -> 占空比下限 70%`
  `DCDC_Current_IN > 8.0A -> 占空比下限 30%`
  `DCDC_Current_OUT > 5.5A -> 占空比下限 80%`
  并在末尾统一做 `0% ~ 100%` 限幅。
- 已补充更强证据：
  根据用户指定源码
  `E:\NTP012_mini\code\AUI_Embedded\Core\Src\sys_ctrl.c`
  中的 `temp_control(float current_temp)` 与 `limit_duty(float duty)`，
  已直接确认旧版温控的真实结构是：
  “温度 PID 计算输出” + “按输入/输出电流做占空比托底” + “最终 0~100 限幅”。
- 已补充设计评估：
  当前 `temperature_control.h/.c` 里使用“全局单例对象 + 函数指针 Init/Step + Getter”的组织方式，对目前仅有单实例、且要求严格复刻旧逻辑的温控模块来说，属于偏重设计。
  更合适的复杂度应为：
  “一个状态结构体 + 若干普通 C 函数”，而不是把函数再塞进结构体。
- 已完成设计收敛：
  当前温控模块已改成轻量封装：
  `TemperatureControlState`
  `TemperatureControlInit()`
  `TemperatureControlStep()`
  模块内部辅助函数保留为 `static`，`sys_ctrl.c` 只保存温控运行态并调用普通函数。
- 已完成氢控/吹扫轻量化抽离：
  当前氢控模块已新增为：
  `HydrogenControlState`
  `HydrogenControlInit()`
  `HydrogenControlStartBlow()`
  `HydrogenControlProcess()`
  `HydrogenControlShutBlow()`
  `HydrogenControlTestProcess()`
  模块内部辅助函数保留为 `static`，`sys_ctrl.c` 只保存氢控运行态并调用普通函数。

## 今日结论
- 前端当前可以用于验证“基础 Modbus 数据是否上传到网页”，但不能直接验证我新增的 `0x30` 诊断快照。
- 如果现在不改代码，用户上板测试时应先只看网页原有 15 个寄存器数据是否刷新：
  系统状态、故障等级、功率、电压、电流、电堆温度、供氢压力、风扇开度、阀门状态、故障码。
- 如果要验证“当前状态、最后一次状态、错误码、触发保护、现场快照”这套新诊断接口，需要后续二选一：
  要么把诊断字段挂到 Modbus 输入寄存器扩展区；
  要么重新启用并兼容 `AA 55` 自定义协议，同时前端增加 `0x30` 请求和解析。
- 已完成本轮“控制重构骨架 + 网页调试接口暴露”的第一阶段工作。
- 已新增 `Core\Control` 目录，并接入 5 个模块：诊断缓存、485 调试载荷打包、状态机骨架、温控、氢控/吹扫。
- Keil 工程 `AUI.uvprojx` 目前已恢复到可打开状态，`Control` 分组已加入。
- 当前旧控制主路径仍然由 `System_StatusSW()` 负责，但入口已经被 `StateMachineStep10ms()` 包住，形成 10ms 跟跑封装。
- 温控逻辑和氢控/吹扫逻辑已经从 `sys_ctrl.c` 中抽到独立模块。
- 当前关于温控“一比一迁移”的判断已补正：
  旧版温控本来就是“温度 PID + 电流相关占空比托底 + 最终限幅”的组合，并非纯温度单变量控制。
- 当前关于“是否设计过度”的判断已落地处理：
  之前那版温控封装确实偏重；本轮已经按“结构体只存运行态数据，接口用普通函数，内部辅助函数用 `static`”收回到轻量方案。
- 当前验证结果：
  `temperature_control.c` 已通过独立语法检查；
  `hydrogen_control.c` 已通过独立语法检查；
  `sys_ctrl.c` 已通过当前语法检查；
  `control_state_machine.c` 已通过当前语法检查；
  `main.c` 已通过当前语法检查；
  `AUI.uvprojx` 已确认无 UTF-8 BOM 且无 CR 换行。

## 今日改动
- 分析文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\PROJECT_DOC.md`
- 目的：
  按用户要求先学习前端项目约束和当前通讯协议说明。
- 分析文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\index.vue`
- 目的：
  确认前端串口连接、周期请求、Modbus 响应解析、设备数据表更新和 provide/inject 数据流。
- 分析文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\MidRightBottom.vue`
- 目的：
  确认网页控制按钮仍发送 Modbus 写寄存器命令，不涉及新增诊断快照命令。
- 分析文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\dcConfig.c`
- 目的：
  确认当前 UART 接收中断只启用 Modbus RTU 简化解析路径。
- 分析文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\ModbusRTU_handle.c`
- 目的：
  确认 15 个输入寄存器的数据来源和网页当前读取路径。
- 分析文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.c`
- 目的：
  记录当前真实 DCDC 控制逻辑入口，避免后续误把历史遗留 `DCDC_Control()` 当作主控逻辑。
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\control_diagnostic.h`
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\control_diagnostic.c`
- 目的：
  增加统一诊断快照缓存，记录当前状态、上一状态、错误码、保护来源、事件等级，以及保护触发时的电压/电流/温度/压力现场量。
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\debug_protocol.h`
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\debug_protocol.c`
- 目的：
  把诊断快照打包成网页上位机可直接解析的自定义 485 调试载荷，当前命令字为 `0x30`。
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\control_state_machine.h`
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\control_state_machine.c`
- 目的：
  先定义 Matlab-friendly / step() friendly 的状态机输入、输出、上下文和状态边界，作为后续替换旧 `System_StatusSW()` 的骨架。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
- 目的：
  在自检失败、DCDC 故障等路径接入 `DiagnosticSyncStatus()` 和 `DiagnosticRecordEvent()`，让停机与故障现场能够被统一记录。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_prot.c`
- 目的：
  在电堆电压、电流、温度、进氢压力、氢瓶压力、氢泄漏、DCDC 温度、环境温度等保护/告警路径接入统一诊断记录。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\ecu_handle.c`
- 目的：
  通过已有自定义 485 协议暴露新的调试接口，网页上位机可读取当前状态、最后一次状态、最后一次错误码、保护来源和现场快照。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\dcConfig\inc\Sys_Config.h`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\dcConfig\src\Sys_Config.c`
- 目的：
  修正头文件保护宏，避免与标准库 `sys/config.h` 的宏名冲突，降低 GCC / 工具链检查时的误报。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\MDK-ARM\AUI.uvprojx`
- 目的：
  新增 `Control` 组并加入 `Core\Control\Inc` 头文件路径，保证新模块可被 Keil 工程管理。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\*.h`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\*.c`
- 目的：
  统一改为 `GB2312/936` 编码，解决 Keil 中文注释乱码问题。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\temperature_control.h`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\temperature_control.c`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
- 目的：
  完成温控轻量化封装，去掉 `GetTemperatureControl()`、函数指针 `Init/Step` 和单例对象包装，
  改为 `TemperatureControlState + TemperatureControlInit()/TemperatureControlStep()`，
  同时保持旧版 `temp_pid_Init()`、`temp_control()`、`limit_duty()` 的控制行为不变。
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\hydrogen_control.h`
- 新增文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\hydrogen_control.c`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\MDK-ARM\AUI.uvprojx`
- 目的：
  完成氢控/吹扫轻量化封装，去掉 `sys_ctrl.c` 内部的
  `get_cycle_params()`、`set_gpio_state()`、`gpio_control_process()`、
  `Test_gpio_control_process()`、`startBlow()`、`shutBlow()` 实现，
  改为 `HydrogenControlState + HydrogenControlInit()/HydrogenControlStartBlow()/HydrogenControlProcess()/HydrogenControlShutBlow()/HydrogenControlTestProcess()`，
  同时保持旧版启动吹扫、运行吹扫、停机吹扫、测试吹扫行为不变。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
- 目的：
  恢复旧主控文件中缺失的运行参数全局变量和 `safe_time_diff()`，
  并把 `TIM1_Base_MspInit()` / `TIM1_Base_MspDeInit()` 的链接属性改回与头文件声明一致，保证当前语法检查通过。
- 新增文档：
  `E:\NTP012_mini\Control_Module_Overview_v1.md`
- 目的：
  说明 3 个新控制模块分别做什么、函数有哪些、调用关系是什么、如何接入 `while(1)`、以及当前计划进度。
- 修改文档：
  `E:\NTP012_mini\Control_Module_Overview_v1.md`
- 目的：
  已同步更新为 5 个控制模块版本，并补充温控、氢控/吹扫轻量接口，
  避免文档仍停留在“氢控/吹扫未抽离”的旧描述。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\control_state_machine.h`
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\control_state_machine.c`
- 目的：
  把原状态机骨架升级为 10ms 跟跑封装，新增 `StateMachineRuntimeInit()`、无参 `StateMachineStep10ms()`、`StateMachineGetOutput()`，
  并保留 `StateMachineModelStep10ms()` 作为后续 Matlab-friendly 纯模型入口。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\main.c`
- 目的：
  主循环不再直接调用 `System_StatusSW()`，改为持续调用 `StateMachineStep10ms()`；
  系统初始化末尾增加 `StateMachineRuntimeInit()`。
- 修改文档：
  `E:\NTP012_mini\Control_Module_Overview_v1.md`
- 目的：
  更新当前真实调用方式和 Mermaid 调用关系，说明 `StateMachineStep10ms()` 已经作为 10ms 壳接入 `while(1)`。

## 下一步
- 第一步：
  不接氢瓶、不启动发电链路，只用网页连接串口，先验证原 Modbus `0x04` 读 15 个寄存器是否能稳定刷新。
- 第二步：
  根据第一步结果决定诊断快照接法：
  更稳妥的方案是把诊断字段扩展到 Modbus 输入寄存器，而不是恢复 `AA 55` 自定义协议。
- 第三步：
  最后再评估 DCDC 主控制代码的重构，不提前碰当前可运行的 DCDC 核心逻辑。

## 当前完成到哪一步
- 已完成：
  调试接口暴露、诊断缓存落地、状态机骨架落地、Keil 工程接入、编码兼容处理、旧版温控限幅逻辑核查、温控封装复杂度评估、温控轻量化封装落地、氢控/吹扫轻量化封装落地、`StateMachineStep10ms()` 跟跑接入。
- 未完成：
  旧状态机内部替换、新状态机直接接管执行器、DCDC 主控制重构。

## 需要我处理的事项
- 用户当前需要执行：
  只接控制器和串口转 485；
  不接氢瓶，不点开机，不手动开进氢阀/排氢阀；
  打开网页后点击连接串口，观察设备数据表和浏览器控制台是否周期收到 `01 04` 响应。
- 需要确认：
  实机测试时重点看 10ms 节拍后自检、启动吹扫、运行吹扫、停机吹扫是否和旧版本一致。
- 需要确认：
  下一步是否采用“Modbus 扩展寄存器”的方式暴露诊断字段；
  这是当前前端最少改动、最容易联调的路径。

## 2026-04-20 本轮更新：诊断字段扩展到 Modbus

## 今天做了什么
- 已把诊断字段扩展进现有 Modbus `0x04` 输入寄存器通道，继续沿用网页当前串口转 485 / Modbus 通讯路径。
- 已保留旧网页读取的 `0x0000~0x000E` 共 15 个输入寄存器，新增诊断字段从 `0x0010` 开始，`0x000F` 作为保留地址。
- 已生成给网页端 AI 使用的前端改造提示词，明确诊断请求帧、字段表、缩放、状态映射和验证要求。
- 已完成 `ModbusRTU_handle.c` 的 `arm-none-eabi-gcc -fsyntax-only` 语法检查，结果通过。
- 已将本轮修改过的 `ModbusRTU_handle.h/c` 转回 `GB2312/936`，避免 Keil 新增中文注释乱码。

## 改了哪些文件
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Inc\ModbusRTU_handle.h`
- 目的：
  新增 `REG_DIAG_*` 诊断输入寄存器宏，定义 `0x0010~0x002C` 的只读诊断字段，并把输入寄存器总数量更新为 `MODBUS_INPUT_REGISTER_COUNT = 0x002D`。
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\ModbusRTU_handle.c`
- 目的：
  在 `0x04` 读输入寄存器时接入 `DiagnosticGetInfo()` 和 `StateMachineGetOutput()`，同一帧只采集一次诊断快照；旧地址返回原有数据，新地址返回诊断字段。
- 新增文档：
  `E:\NTP012_mini\NTP012_Frontend_Modbus_Diagnostic_Prompt.md`
- 目的：
  给网页端 AI 一份可直接执行的改造提示词，避免前端误走 `AA 55` 自定义协议或误发控制命令。

## 当前完成到哪一步
- 已完成：
  嵌入式侧诊断字段通过 Modbus 输入寄存器暴露。
- 已完成：
  前端读取诊断区的推荐请求帧已给出：`01 04 00 10 00 1D 31 C6`。
- 未完成：
  网页 UI 还未修改，当前仍需要前端 AI 根据提示词新增“诊断详情”显示区。

## 下一步准备做什么
- 等前端 AI 完成页面改造后，先只接串口转 485，不接氢瓶、不启动发电链路，验证原 15 寄存器和新增诊断寄存器是否都能稳定刷新。
- 若网页能读到诊断字段，再结合半小时莫名停机问题，重点观察 `activeBugNumber`、`lastBugNumber`、`protectId`、`severity`、`triggerCount`、`currentStatus`、`lastStatus`。
- DCDC 主控逻辑仍暂不重构，继续保持“最后再动”的策略。

## 需要用户处理的事项
- 需要用户把 `E:\NTP012_mini\NTP012_Frontend_Modbus_Diagnostic_Prompt.md` 交给负责前端的 AI。
- 需要用户要求前端 AI 只改 UI 和 Modbus 解析，不要新增任何自动启动、开阀、DCDC 使能等控制动作。
- 需要用户上板验证时先走低风险链路：只连网页和串口转 485，先看诊断字段是否刷新。

## 2026-04-22 本轮更新：修复前端诊断显示“未知”

## 今天做了什么
- 排查了前端新增诊断面板显示“未知”的原因。
- 确认 `DiagnosticPanel.vue` 单独 `inject()` 了状态映射表，但 `index.vue` 之前只把映射表放进 `serialPort` 对象里，没有单独 `provide()`。
- 已在 `index.vue` 中补充单独 `provide()`，让诊断面板能拿到状态机状态、旧系统状态、保护来源、事件等级和 DCDC 使能映射表。
- 已执行 `npm run build`，构建通过。

## 改了哪些文件
- 修改文件：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\index.vue`
- 目的：
  补齐 `DiagnosticPanel.vue` 实际依赖的 5 个映射表注入入口，解决有效数值被显示成 `未知(0)` 的问题。

## 当前完成到哪一步
- 已完成：
  前端诊断面板映射表接线修复。
- 已验证：
  前端生产构建通过。
- 待实机确认：
  连接板子后，诊断面板状态文字应从 `未知(0)` 变为 `自检/待机/无保护来源/无事件/未使能` 等明确文本。

## 下一步准备做什么
- 如果页面不再显示 `未知`，说明本轮问题已解决。
- 如果页面仍显示 `v0` 或所有数值一直为 `0`，下一步需要查诊断请求帧是否真的收到响应，以及板子是否已烧录包含 Modbus 诊断寄存器扩展的最新嵌入式固件。

## 需要用户处理的事项
- 需要用户重新运行或部署前端构建产物后连接串口确认显示。
- 如果仍异常，需要用户反馈浏览器控制台里是否出现 `诊断数据解析完成:` 以及里面的 `diagVersion` 值。

## 2026-04-22 本轮更新：评审同事测试用例

## 今天做了什么
- 已读取并分析 `E:\NTP012_mini\wang\燃料电池测试用例20260420.xlsx`。
- 已按当前 NTP012 控制器代码、Modbus/485 调试链路、状态机行为、DCDC 风险和板子约 280W 级能力逐条评审。
- 已生成不覆盖原文件的评审结果表：
  `E:\NTP012_mini\wang\燃料电池测试用例20260420_评审意见.xlsx`

## 改了哪些文件
- 新增文件：
  `E:\NTP012_mini\wang\燃料电池测试用例20260420_评审意见.xlsx`
- 目的：
  给同事一份可直接看的评审表，包含“总体结论”“逐条评审”“建议补充用例”三张表。

## 当前完成到哪一步
- 已完成：
  识别出原测试表共有 35 条正式用例。
- 已完成：
  标出重复编号：`TC_03_001` 重复 3 次，`TC_04_001` 重复 5 次。
- 已完成：
  标出当前不适用或错误项：10kW 功率口径、CAN 收发、开机进入自检、急停进入严重关机、通信中断下位机自动检测故障、风扇故障自动检测等。

## 下一步准备做什么
- 建议先把测试用例拆成三个阶段：
  低风险上电/通信诊断、带氢低功率运行、保护/故障注入。
- 后续如果用户需要，可以基于评审意见直接重写一版“给纯测试同事可执行”的新版测试用例 Excel。

## 需要用户处理的事项
- 需要用户让同事先按评审意见改表，不要直接按当前原表执行高风险项。
- 需要用户明确是否要我继续生成一版正式新版测试用例。

## 2026-04-27 本轮更新：生成项目外发提示词

## 今天做了什么
- 已根据当前项目真实结构、代码主链路、历史包袱和调试现状，整理出一份“项目打包外发专用提示词”。
- 这份提示词的目标是让外部 AI 或协作者先读对文件、先认清真实控制入口，再决定是否改代码，避免误把历史残留和现网主链路搞混。

## 改了哪些文件
- 新增文件：
  `E:\NTP012_mini\项目外发提示词_20260427.md`
- 目的：
  给项目外发、交接、交给其他 AI 分析时直接使用，减少沟通成本和错误假设。

## 当前完成到哪一步
- 已完成：
  外发提示词已经落地成文件。
- 已覆盖：
  项目背景、先读文件顺序、状态机现状、DCDC 真正入口、温控/氢控抽离情况、485/Modbus 诊断链路、功率边界和推荐分析顺序。

## 下一步准备做什么
- 如果用户后续需要，我可以继续把这份提示词改成：
  1. 偏“让 AI 做代码分析”的版本
  2. 偏“让供应商/同事做人类交接”的版本
  3. 偏“只聚焦嵌入式”的精简版本

## 需要用户处理的事项
- 用户可以直接把 `E:\NTP012_mini\项目外发提示词_20260427.md` 和压缩包一起发出去。
