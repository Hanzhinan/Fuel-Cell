# Code Worker Risks

最后更新：2026-04-20

## 本轮检查记录
- 2026-04-20：
  本次检查无新增风险。
- 2026-04-20：
  已补充温控核查结论，确认抽离版温控中的电流限幅来自旧版 `limit_duty()` 原始行为，本次检查无新增风险。
- 2026-04-20：
  已完成温控轻量化封装，移除 `GetTemperatureControl()` 与函数指针封装；本次检查无新增风险。
- 2026-04-20：
  已完成氢控/吹扫轻量化封装，新增 `hydrogen_control.h/.c`，并确认 `hydrogen_control.c` 与 `sys_ctrl.c` 当前语法检查通过；本次检查无新增风险。
- 2026-04-20：
  已完成 `StateMachineStep10ms()` 10ms 跟跑接入，新增风险 7：旧 `System_StatusSW()` 的调用频率从主循环每轮调用变为 10ms 节拍调用，需要实机确认时序一致性。
- 2026-04-20：
  已学习前端项目和当前 485 通讯路径，新增风险 8：嵌入式新增 `0x30` 诊断快照接口当前不在前端 Modbus 轮询路径内，且自定义 `AA 55` 接收路径当前未启用。

## 今日新增风险
- 风险 1：
  新状态机目前只是骨架，尚未真正承接温控、氢控/吹扫和 DCDC 联动逻辑。
- 影响范围：
  影响后续如果误以为 `Core\Control` 已经替代旧主控逻辑，会导致测试结论失真。
- 触发条件：
  直接让 `StateMachineStep10ms()` 接管硬件输出，而没有先完成跟跑验证和状态输出对齐。
- 当前证据：
  温控与氢控/吹扫已经抽到 `Core\Control`，`StateMachineStep10ms()` 已接入主循环；
  但 `System_StatusSW()` 仍是唯一执行器主控逻辑；
  DCDC 起停、供氢入口阀动作、保护后关机流程仍在 `sys_ctrl.c` 中实际执行。
- 临时规避方式：
  当前继续保留 `System_StatusSW()` 为唯一执行器主控，新状态机只允许先跟跑、先观察。
- 是否需要我介入：
  暂不需要拍板。
  已按“新状态机先跟跑，不立刻接管硬件”的方式实施。
- Owner：
  Code Worker
- 状态：
  Tracking
- 风险 2：
  `sys_ctrl.c` 旧主控文件职责仍然过重，后续整体替换风险较高。
- 影响范围：
  影响后续大规模重构时的验证效率，也意味着老逻辑里可能还藏着触发停机的非预期行为。
- 触发条件：
  尝试直接整体重构 `System_StatusSW()` 或把它一次性拆散。
- 当前证据：
  本轮已修复 `sys_ctrl.c` 当前语法检查问题，但主状态流转、DCDC 起停、供氢入口阀动作、保护后关机流程仍集中在 `System_StatusSW()`。
- 临时规避方式：
  新模块先独立建设，先拆外围逻辑，避免一次性深入改 `sys_ctrl.c` 主体。
- 是否需要我介入：
  需要。
  需要用户接受“分阶段拆旧文件”的策略，不建议一步推倒重来。
- Owner：
  Code Worker
- 状态：
  Tracking
- 风险 3：
  `AUI.uvprojx` 对编码和换行格式比较敏感，错误的字节格式会导致 Keil 直接拒绝读取工程。
- 影响范围：
  影响整个工程是否可打开，也影响后续继续给工程加组/加文件的安全性。
- 触发条件：
  使用会自动写入 UTF-8 BOM 或 CRLF 的工具直接改 `AUI.uvprojx`。
- 当前证据：
  本轮开发中 `AUI.uvprojx` 一度无法被 Keil 读取，最后改回接近旧工程的字节格式后恢复可打开。
- 临时规避方式：
  后续修改 `AUI.uvprojx` 前先保留一份可打开备份，写回时保持与旧工程一致的编码/换行风格。
- 是否需要我介入：
  否。
  当前已恢复，但后续再改工程文件时需要继续小心。
- Owner：
  Code Worker
- 状态：
  Tracking
- 风险 4：
  新控制文件的中文注释如果被工具保存成 UTF-8，Keil 里会再次出现乱码。
- 影响范围：
  影响代码可读性、评审效率，以及后续同事在 Keil 里定位逻辑的速度。
- 触发条件：
  使用默认 UTF-8 保存 `Core\Control` 下的新 `.c/.h` 文件。
- 当前证据：
  用户已明确说明 Keil 侧使用 `GB2312`，VSCode 切换 `GB2312` 后显示正常。
- 临时规避方式：
  目前已将新控制文件转成 `GB2312/936`，后续新增控制文件也要保持同样编码。
- 是否需要我介入：
  否。
  当前已处理，但以后继续新增文件时需要保持一致。
- Owner：
  Code Worker
- 状态：
  Tracking
- 风险 5：
  当前温控封装曾采用“单例对象 + 函数指针方法”的写法，对单实例、强等价迁移场景来说复杂度偏高，容易让后续氢控抽离继续走向过度设计。
- 影响范围：
  之前影响温控/氢控代码可读性、排障效率，以及后续把旧控制逻辑逐项对齐时的核对成本。
- 触发条件：
  继续沿用旧版 `temperature_control` 对象化模板去抽离 `hydrogen_control`。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Inc\temperature_control.h`
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\temperature_control.c`
  当前模块已改为 `TemperatureControlState + TemperatureControlInit()/TemperatureControlStep()`；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
  也已取消 `GetTemperatureControl()`、函数指针 `Init/Step` 的三层间接调用。
- 临时规避方式：
  已执行轻量化改造；
  后续氢控/吹扫抽离时继续沿用“结构体只保存运行态数据 + 普通 Init/Step 函数 + static 内部辅助函数”的方式，不再继续扩大抽象层级。
- 是否需要我介入：
  否。
  温控已完成回收；后续只需要在氢控抽离时保持同样轻量模式。
- Owner：
  Code Worker
- 状态：
  Closed

- 风险 6：
  氢控模块目前只抽离了吹扫/氢气输出阀调度，供氢入口阀状态入口动作仍留在旧状态机里。
- 影响范围：
  影响后续如果误以为 `hydrogen_control.c` 已经完全承接所有供氢动作，会导致状态机接管范围判断过宽。
- 触发条件：
  直接让新状态机认为氢控模块已经能独立控制全部供氢链路。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\hydrogen_control.c`
  当前只控制 `HSD_H2out_ctrl_ENABLE / DISABLE`；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
  中仍存在 `HSD_H2in_ctrl_ENABLE / DISABLE` 状态入口动作。
- 缓解动作：
  后续状态机接管前，单独评审供氢入口阀动作是否继续留在状态机层，还是再封装进氢控模块。
- Owner：
  Code Worker
- 状态：
  Tracking

- 风险 7：
  `System_StatusSW()` 的实际调用频率已从原来 `while(1)` 每轮调用，变为 `StateMachineStep10ms()` 内部 10ms 节拍调用。
- 影响范围：
  影响所有依赖 `System_StatusSW()` 周期调用的旧逻辑，包括自检延时、启动吹扫、运行吹扫、温控、保护轮询、停机吹扫和状态诊断同步。
- 触发条件：
  如果旧逻辑里存在依赖“比 10ms 更快的主循环调用”的隐含假设，实机可能出现响应变慢或边沿检测节拍变化。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\main.c`
  已将 `System_StatusSW()` 替换为 `StateMachineStep10ms()`；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Control\Src\control_state_machine.c`
  中 `StateMachineStep10ms()` 使用 `STATE_MACHINE_STEP_PERIOD_MS = 10U` 做节拍门控。
- 缓解动作：
  当前没有改动旧状态机内部逻辑；
  语法检查已通过；
  下一步需要上板观察自检、启动、运行、告警、关机流程是否与旧版本一致。
- Owner：
  Code Worker
- 状态：
  Tracking

- 风险 8：
  当前新增的 `0x30` 诊断快照接口与网页上位机实际通讯路径不一致。
- 影响范围：
  用户如果直接用当前网页测试，会看到原有 15 个 Modbus 输入寄存器数据刷新，但看不到新增诊断快照字段；
  容易误判为“诊断接口没有数据”或“网页没有上传”。
- 触发条件：
  使用当前前端 `index.vue` 的默认轮询请求 `01 04 00 00 00 0F B0 0E` 测试新增诊断快照。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\index.vue`
  当前只寻找 `0x01 + 0x04` 帧头并解析 30 字节数据区；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\dcConfig.c`
  当前 UART 接收中断调用 `SerialProtocol_Simple_ProcessByte()`，`SerialProtocol_ProcessByte()` 自定义协议路径被 `#if 0` 关闭；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\ecu_handle.c`
  中 `DEBUG_PROTOCOL_CMD_DIAGNOSTIC = 0x30` 位于自定义协议回调路径。
- 缓解动作：
  短期测试先只验证原 Modbus 15 寄存器是否正常刷新；
  后续建议把诊断字段扩展为 Modbus 输入寄存器，而不是立刻恢复 `AA 55` 自定义协议，减少前后端改动面。
- Owner：
  Code Worker
- 状态：
  Tracking

- 风险 9：
  DCDC 真实主控逻辑在 `DCDC_TEST_Driver.c`，历史遗留 `DCDC_Control()` 名字容易误导后续重构。
- 影响范围：
  后续做 DCDC 重构或状态机接管时，如果误改 `DCDC_Control()` 而没有理解 `DCDC_Control_ISR()`，会出现“代码改了但板子行为没变”或误伤中断闭环控制的风险。
- 触发条件：
  继续按文件名或函数名直觉把旧 `dcdc.c/h` 当作主控逻辑入口。
- 当前证据：
  用户已明确说明当前真正 DCDC 控制逻辑在
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.c`；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\dcConfig.c`
  中 TIM5 周期回调实际调用 `DCDC_Control_ISR()`。
- 缓解动作：
  后续所有 DCDC 相关分析优先从 `DCDC_TEST_Driver.c/h` 和 TIM5 中断路径开始；
  旧 `DCDC_Control()` 暂不删除，先标记为历史遗留，避免大规模清理引入新风险。
- Owner：
  Code Worker
- 状态：
  Tracking

- 风险 10：
  前端如果把新增诊断响应直接喂给旧的 15 寄存器解析逻辑，可能导致页面显示错位或误判诊断字段无效。
- 影响范围：
  影响网页上位机诊断详情显示，不影响嵌入式控制逻辑和旧 15 个输入寄存器的兼容性。
- 触发条件：
  前端新增 `01 04 00 10 00 1D 31 C6` 诊断请求后，没有按请求上下文或响应字节数区分普通数据响应和诊断数据响应。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\index.vue`
  当前只按已有 `01 04 00 00 00 0F B0 0E` 的 15 寄存器数据结构解析；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Inc\ModbusRTU_handle.h`
  已新增 `0x0010~0x002C` 诊断输入寄存器；
  `E:\NTP012_mini\NTP012_Frontend_Modbus_Diagnostic_Prompt.md`
  已明确要求前端区分两类响应。
- 缓解动作：
  已生成前端提示词，要求新增第二个周期读请求，并按响应字节数 `0x3A` 或请求上下文独立解析诊断字段；
  前端只显示诊断信息，不新增自动启动、开阀或 DCDC 使能命令。
- 是否需要我介入：
  需要用户转交前端提示词给网页端 AI，并要求前端 AI 保持只读诊断显示。
- Owner：
  Frontend AI / 用户确认
- 状态：
  Tracking

- 风险 11：
  前端诊断面板依赖的映射表没有被单独 `provide()`，导致有效诊断值显示为 `未知(0)`。
- 影响范围：
  影响网页诊断面板的状态、保护来源、事件等级、DCDC 使能等文本显示；不影响 Modbus 请求发送和下位机控制逻辑。
- 触发条件：
  `DiagnosticPanel.vue` 使用 `inject('stateMachineStateMap')` 等方式获取映射表，而父组件只在 `serialPort` 对象里提供这些映射表。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\DiagnosticPanel.vue`
  第 218~222 行单独 `inject()` 多个映射表；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\src\views\screen\index.vue`
  本轮已在第 994~998 行补充单独 `provide()`。
- 缓解动作：
  已补齐 `provide("stateMachineStateMap")`、`provide("legacySystemStatusMap")`、`provide("protectIdMap")`、`provide("severityMap")`、`provide("dcdcEnableMap")`；
  已执行 `npm run build`，构建通过。
- 是否需要我介入：
  需要用户实机刷新页面确认；如果仍显示 `v0`，转入诊断帧接收/固件版本检查。
- Owner：
  Code Worker / 用户实机确认
- 状态：
  Closed

- 风险 12：
  当前同事测试用例与 NTP012 当前硬件/软件边界不一致，若直接执行可能造成误判或高风险测试。
- 影响范围：
  影响测试计划、验收结论和实机安全；尤其影响 DCDC 高功率/过流测试、带氢测试、CAN 通信测试和状态机验收。
- 触发条件：
  直接按 `燃料电池测试用例20260420.xlsx` 执行，例如按“小于10kW”作为功率口径、执行 CAN 收发验收、用 15A 过流试验、认为开机命令进入自检、认为急停进入 `SYSTEM_CRITICAL_SHUTDOWN`。
- 当前证据：
  `E:\NTP012_mini\wang\燃料电池测试用例20260420.xlsx`
  存在 10kW 口径、CAN 用例、重复编号和状态跳转预期错误；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\main.c`
  上电后直接置 `SYSTEM_SELF_TESTING`；
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\ModbusRTU_handle.c`
  当前急停命令进入 `SYSTEM_PROTECT_SHUTDOWN`；
  `E:\NTP012_mini\问题回答.txt`
  已记录当前板子建议按约 280W 级测试。
- 缓解动作：
  已生成评审表 `E:\NTP012_mini\wang\燃料电池测试用例20260420_评审意见.xlsx`；
  建议先重排为“低风险上电/通信诊断、带氢低功率运行、保护/故障注入”三阶段，不直接执行原高风险用例。
- 是否需要我介入：
  需要。
  如果用户确认，我可以继续生成一版正式新版测试用例 Excel。
- Owner：
  Code Worker / 用户确认 / 测试同事
- 状态：
  Tracking

## 阻塞项
- 当前无硬阻塞项。
- 当前最关键的是重构路径选择，不是工具链阻塞。

## 备注
- 当前共有 10 项需要持续跟踪的有效风险；风险 5、风险 11 已关闭。
- 2026-04-27 备注：
  本次生成的是项目外发提示词，无新增风险。
- 风险 8 本轮补充：
  嵌入式侧已通过 Modbus 输入寄存器补上诊断字段通道，`0x30` 自定义协议与当前网页路径不一致的问题已被规避一半；
  但前端 UI 尚未改造完成，所以仍保持 Tracking。
- 补充说明：
  关于“温控是否被擅自加入电流变量”的疑问，当前证据显示不是新增风险，而是旧版控制行为在源码缺失后造成的认知偏差。
- 当前证据：
  `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\MDK-ARM\AUI\sys_ctrl.o`
  反汇编可见旧版 `limit_duty()` 确实比较了 `14.0A / 8.0A / 5.5A` 三个阈值，并分别对应 `70% / 30% / 80%` 的占空比下限。
- 更强证据：
  `E:\NTP012_mini\code\AUI_Embedded\Core\Src\sys_ctrl.c`
  源码中的 `limit_duty()` 和 `temp_control()` 已直接确认上述逻辑，无需再依赖反汇编做行为判断。
