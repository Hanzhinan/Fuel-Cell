# DCDC 整体优化清单

## 0. 优化大纲

> 当前排序按现场风险和验证价值排列，不按代码模块顺序排列。优先处理会导致过压、过流、烧板或误判的事项。
> 后续默认固定本大纲编号和顺序，只更新勾选状态、进展说明和验证结论；除非明确要求重新排序，否则不再轻易改动大纲。

- [x] 1. 优化保护链和过压兜底：当前阶段完成；已把保护链分成控制性兜底、DCDC 内部硬保护、外层输入保护三层。PFM/硬 PFM 负责提前压轻载和大卸载过压，不置故障；DCDC 内部硬保护负责输出过压 62V、输入硬过流 20A、输入硬欠压 12V 时最终关 PWM；外层输入保护负责 50/58V、15.0/14.5V、14/15A 的报警/关机和 UI 诊断。2026-05-27 已按《燃料电池控制系统开发要求》把 15V~18V 作为电堆额定工作区，不再把 18V 当作欠压故障边界。
- [x] 2. 优化 DCM 极轻载控制：当前阶段完成；已验证 DCM 缺少输出电压反馈会导致轻载电压偏高，已加入快速降 duty、普通 PFM、硬 PFM 连续关 PWM。2026-05-24 实测 54V 目标、19.6V 输入、120Ω 到 1000Ω 轻载链路最高约 58.9V/59.1V，无 DCDC 过压保护；2026-05-25 继续收紧硬 PFM 后，1000Ω 极轻载约 55.97V~56.00V，PFM/硬 PFM 当前参数先冻结。
- [ ] 3. 优化启动过程：进行中；启动 duty 限速已按启动/运行分开处理，`SYS_STARTUP -> SYS_RUN_CV / SYS_RUN_CC` 已加入连续确认；2026-05-27 已把启动输入功率改为电堆友好爬坡：`24W` 初始保险值，Vin 正常时按 `20W/s` 放开，Vin 高于 `18V` 且输出低于软目标超过 `3V` 时按 `60W/s` 快速放开，Vin 低于 `15V` 时按 `40W/s` 回退，`160W` 仅作为启动阶段最大封顶；同时允许硬 PFM 在 `SYS_STARTUP` 介入，超轻载启动时输出跑在软目标前面就先关 PWM 等软目标追上。该版本待复测 500Ω 超轻载启动和 23Ω 重载启动后再重新勾选完成。
- [x] 4. 优化输入恒流控制：当前阶段完成；UI 设置的 `TargetCurrent` 经 `DCDC_SetTargets()` 进入 `gDcdcRequestedInputCurrentLimit`，再同步为运行限流 `gDcdcInputCurrentLimit`。启动阶段叠加电堆友好输入功率爬坡限流，运行后回到 UI 设置限流；过压快降流 `300A/s`、欠压快升流 `50A/s` 已验证有效，当前参数先冻结。
- [x] 5. 优化输出恒压控制：当前阶段完成；轻载高压侧已由 DCM trim + PFM/硬 PFM 兜底压住，2026-05-25 1000Ω 极轻载稳定在约 56V；电压环积分下限已从负值收紧到 0，避免轻载/过压后负积分拖慢切重载恢复。2026-05-25 复测 `48V/5A`、`54V/8A`、快切和极轻载均通过，后续 PI 调参作为单独精调项处理。
- [x] 6. 优化 CC/CV 切换和状态机：CC/CV 切换当前阶段完成；已给 `SYS_RUN_CV` / `SYS_RUN_CC` 切换增加迟滞和连续计数，并收紧 CC 进入/退出条件。2026-05-24 实测 `48V/5A/23Ω ↔ 33Ω` 快速负载切换时，DCDC 故障码为 0，输出最高约 `50.6V`，状态切换能跟随负载动作，不再表现为无负载变化时自激抖动。启动完成稳定计数已归入第 3 项启动过程继续验证。
- [x] 7. 优化 LEB：已保留前沿消隐思想，不再建议跳过整个 DCDC ISR，只屏蔽不可信电流样本。
- [ ] 8. 优化 ADC 采样：进行中；软件去尖峰已有方向，当前先不改 ADC2/PWM 触发时序，已增加 `cur10/curCtl10/uiCur10` SWO 观测量，用于区分 ADC 原始输入电流、控制用输入电流和 UI/CSV 显示电流。2026-05-24 先给 DCDC 控制用输入电流增加局部一阶滤波，硬过流保护仍使用原始 `i_input`；同日实测台式输入电源 5.38~5.40A 稳定而 UI/CSV `stack_current` 抖动，已在 `modbus_registers.c` 给 UI/CSV 电堆电流增加按 200ms 时间门控的一阶显示滤波，控制和保护链仍使用原始采样。2026-05-24 已把 ADC2 DCDC 快速通道采样时间统一延长到 84 cycles，降低源阻抗和开关瞬态导致的采样毛刺概率；2026-05-25 试探性调整到 144 cycles 后没有看到明显收益，已回退到 84 cycles。PWM 同步 ADC 尚未做，后续再评估。
- [x] 9. 优化目标来源：当前阶段完成；外部通过 `DCDC_SetTargets()` 提交 `TargetVoltage / TargetCurrent`，DCDC 内部统一限幅和变化率限制，54V 目标和 10A 输入限流已现场验证。`host_handle.c`、`flash_helper.c` 后续计划移除/重写，不再作为当前 DCDC 目标来源依据。
- [x] 10. 优化停机和复位：当前阶段完成；已补齐 PFM/硬 PFM、DCM trim、duty 记忆等启动/停止清理，并把 DCDC 内部过流、过压、输入欠压连续计数改为可复位的文件级状态。2026-05-25 最新 CSV 显示复位/重新启动后可正常升到 54V，DCDC 故障码为 0；2026-05-26 已把 `DCDC_Start()` 调整为先清 CCR 再启动 PWM，默认启动、停机后启动、复位后启动均无异常；现场已出现 DCDC 过压，UI 正确显示 DCDC 过压并自动停机，故障可见性和停机边界当前阶段通过。
- [x] 11. 优化调试可见性：当前阶段完成；已有 SWO + 串口 CSV 观察路径。默认 SWO 只保留 `vin10/cur10/curCtl10/state/uiCur10`，减少 ST-LINK SWV 丢字粘连；详细 DCDC 快照通过 `SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE` 临时打开，可恢复 `ref10/tgt10/lim10/leb/curWin10/dcm10k/pfm/ccCnt` 等细项。电子负载电阻值仍需人工记录。
- [ ] 12. 优化代码可维护性：持续进行；已补部分中文注释和参数说明，已删除 DCDC ISR 内 `update_system_data()` 旧调用，避免 UI/Modbus 缓存刷新压在 10kHz 控制链路里；已删除历史 `DCDC_Driver.c/h`，当前只保留 `DCDC_TEST_Driver.c/h` 作为 DCDC 主控文件；已删除 `V_IN_MAX_LIMIT`、`ILOOP_INTEGRAL_MAX`、`I_DCM_BOUNDARY`、`STOP_TIME_MAX` 等未用宏，并修正 `DUTY_MAX` 等误导注释；已删除 `ff/fb/debug_step/duty_cyclexx/duty_cycle1x` 旧全局调试变量；已把 DCM 判定里的 `3.0A/4.0A/0.01 duty` 提取为宏但不改数值；已补清 `V_IN_MIN_LIMIT` 和 `I_CRITICAL_LIMIT` 是 DCDC 内部硬兜底而非外层正式保护；已整理停机斜坡宏注释，并把停机完成判断收口到 `STOP_CURRENT_MIN`；后续继续去真正仍在用的魔法值和整理旧说明。

## 1. 一句话结论

当前 DCDC 不是只有 LEB 或 ADC 一个问题。完整看下来，主要问题分成 6 条链：

- 采样链：ADC2 连续 DMA 采样，没有和 PWM 相位同步，输入电流很容易采到 MOS 开关尖峰。
- 目标链：曾经存在 `V_BUS_TARGET`、`gDcdcTargetVoltage`、`gDcdcInputCurrentLimit`、`TargetVoltage`、`TargetCurrent` 没有统一的问题；当前已统一到 `DCDC_SetTargets()`，后续只做回归验证和遗留入口清理。
- 启动链：软启动电压目标、输入电流目标、duty 限速之间没有完全对齐，而且启动 duty 限速逻辑有明显分支错误。
- 控制链：CV/CC/DCM 切换依赖噪声电流，缺少迟滞和去抖；DCM 轻载分支电压反馈太弱。
- 保护链：内部硬保护和外层输入保护阈值不同是有意分层；DCDC 内部只做最后关 PWM 兜底，外层负责正式报警/保护和 UI 诊断。
- 可观测链：关键变量能 Watch，旧 `ff/fb/duty_cycle1x` 调试变量已删除，后续以 SWO 诊断量和核心控制变量为准。

建议路线：

```text
先守住保护边界和极轻载过压
再固定已验证的启动输入功率限流
再整理输入恒流、输出恒压、CC/CV状态切换
再补采样可信度和PWM同步ADC
最后做目标来源、停机复位、代码可维护性收尾
```

2026-05-21 现场进展更新：

- DCM 轻载缺少输出电压反馈的问题已经通过 `dcmVoltageTrim` 初步验证，38V/48V 轻载偏高现象明显改善。
- 负载快切时，单纯调 DCM 不够，实际还需要处理输入电流参考 `i_ref_ramped` 的升降速度。
- 已增加“输出过压快速降流”和“输出欠压快速升流”的小补丁，用于抑制 23Ω/33Ω/43Ω 快切时的过冲和掉压。
- 最新现场结果约为：23Ω ↔ 33Ω 快切 `47.35V ~ 50.15V`，33Ω ↔ 43Ω 快切 `48V ~ 49V`，明显好于前面的 `55V/56V` 过冲和 `41V~43V` 掉压。
- 目标来源决策：外部只暴露 `TargetVoltage / TargetCurrent` 作为设置入口；DCDC 内部默认值、限幅和控制解释权以 `DCDC_TEST_Driver.c` 为准，不继承抄来工程中不适配本板子的 CAN/Flash 控制假设。
- 已增加目标同步第一步：通信层通过 `DCDC_SetTargets()` 提交目标请求，启动前立即接收有效目标，运行中按斜率跟随，避免上位机从 48V 立刻写 30V 时目标阶跃。
- 已增加电堆友好启动输入功率爬坡：运行目标仍允许使用外部设置的 `TargetCurrent`，但 `SYS_STARTUP` 阶段先从 `24W / 当前输入电压` 起步；Vin 高于 `15.5V` 时允许普通放开，Vin 高于 `18V` 且输出明显追不上软目标时快速放开，Vin 低于 `15V` 时回退，`160W` 只作为启动最大封顶。
- 当前不建议继续盲目加大快降/快升参数；最新轻载记录显示最高约60.7V，已经接近内部62V过压阈值，下一步优先处理极轻载过压，再继续整理状态机。

2026-05-24 现场进展更新：

- PFM/硬 PFM 极轻载兜底已完成当前阶段验证：普通 PFM 负责目标上方小过压时跳脉冲，硬 PFM 在高过压时连续关 PWM，避免“一拍 PWM 仍然补能量过多”。
- 原问题复现：普通 PFM 下 `220Ω -> 320Ω`、`300Ω/310Ω` 附近会冲到 `60V~62V`，并触发 DCDC 输出过压保护。
- 硬 PFM 后验证链路：`120Ω -> 220Ω -> 230Ω -> 240Ω -> 250Ω -> 260Ω -> 270Ω -> 280Ω -> 290Ω -> 300Ω -> 310Ω -> 320Ω -> 330Ω -> 340Ω -> 350Ω -> 500Ω -> 700Ω -> 800Ω -> 900Ω -> 1000Ω`。
- 复测日志：`C:\Users\qianjin.chen\Downloads\NTP012_run_20260524_110555.csv`，`C:\Users\qianjin.chen\STMicroelectronics\STM32CubeProgrammer\SWV_Log\swv.log`。
- 复测结果：CSV 最高输出约 `58.9V`，SWO 最高输出约 `59.1V`，`DCDC fault_code = 0`，`force_shutdown = 0`，`pfmHard active = 38 次`，普通 `PFM active = 166 次`。
- 结论：54V 目标、19.6V 输入、轻载到 1000Ω 的场景下，极轻载过压已从“接近/触发 62V 内部过压保护”改善为“压在约 59V 内且不触发 DCDC 保护”。PFM/硬 PFM 参数先冻结，不再继续调参。
- 下一项重点转为启动状态机和输入电流采样可信度：`SYS_RUN_CV` / `SYS_RUN_CC` 切换迟滞和连续计数已完成当前阶段验证；2026-05-24 的 `48V/5A/23Ω ↔ 33Ω` 快速负载切换日志显示，状态切换能跟随负载动作，DCDC 故障码为 0，输出最高约 `50.6V`。启动完成稳定计数已加入代码，后续不继续在 CC/CV 上局部调参，优先继续处理输入电流抖动和 ADC/LEB 采样可信度。
- 调试日志收口：默认关闭 `SENS` 物理量 SWO 快照，DCDC 侧保留 `vin10/cur10/curCtl10/state`，Modbus 侧保留 `uiCur10`；需要看 PFM/DCM/目标链路时再打开 verbose。
- ADC 采样收口第一步：ADC2 仍保持连续 DMA 和软件启动，不直接切 PWM 同步采样；先把 DCDC 快速通道采样时间从 28/84 cycles 混用统一为 84 cycles，优先降低采样毛刺风险。

2026-05-25 现场进展更新：

- 54V/8A/23Ω 启动复测：重新烧录并按复位键后，23Ω 启动可正常升到约 `54.38V`；单次烧录后首次启动曾出现只到 `38V~40V` 的偶发现象，当前判断更像复位/启动时序或状态残留，未作为稳定复现问题继续改控制。
- 停机/复位边界补丁复测：`C:\Users\qianjin.chen\Downloads\NTP012_run_20260525_125631.csv` 显示，复位后 `54V/8A` 可正常启动升压，升压段输出最高约 `54.8V`，稳定段约 `53.7V~54.0V`，`dcdc_fault_code = 0`；对应 SWO 未出现 `force_shutdown`。2026-05-26 继续补充启动 PWM 顺序安全处理，`DCDC_Start()` 已改为先清 CCR 再启动 PWM，默认启动、停机后启动、复位后启动复测均无异常；现场已出现 DCDC 过压，UI 正确显示 DCDC 过压并自动停机，因此第 10 项当前阶段完成。
- ADC 采样窗口试探验证：`C:\Users\qianjin.chen\Downloads\NTP012_run_20260525_132446.csv` 显示，`144 cycles` 下仍可正常升到 54V，`dcdc_fault_code = 0`；但 SWO 有效窗口显示 `curWin10` 原始输入电流仍约 `4.3A~8.0A`，`curCtl10` 约 `5.5A~7.3A`，与 `84 cycles` 相比没有明显降噪收益。结论：不继续加大采样时间，代码回退到 `84 cycles`，后续若要根治采样噪声，应评估 PWM 同步 ADC 或硬件采样前端。
- 大卸载过压处理：`30Ω -> 130Ω` 由“等电压环/电流环慢慢降”改为 RUN_CV 下硬 PFM 直接兜底。当前硬 PFM 只要求 `system_state == SYS_RUN_CV`，输出高于目标 `2V` 即连续关 PWM，输出回到目标上方 `0.8V` 内退出。
- 大卸载验证结果：最新 CSV `C:\Users\qianjin.chen\Downloads\NTP012_run_20260525_115640.csv` 显示，`30Ω -> 130Ω` 后最高约 `55.4V`，`dcdc_fault_code = 0`，说明硬 PFM 刹车有效。
- 极轻载验证结果：`1000Ω` 输出约 `55.97V~56.00V`，比之前约 `56.69V` 更稳，当前 PFM/硬 PFM 参数先冻结。
- 加载瞬态优化：`DCDC_UV_FAST_RISE_A_PER_S` 从 `20A/s` 提高到 `50A/s`，用于在输出低于目标 2V 且输入电流未贴限流时更快提高 `i_ref_ramped`。最新 CSV `C:\Users\qianjin.chen\Downloads\NTP012_run_20260525_122021.csv` 显示，`130Ω -> 30Ω` 后仍有短时低谷，但约 0.3s 内恢复到 54V 附近，现场反馈恢复效果明显变好；当前 50A/s 作为阶段冻结值，不继续加大。
- 当前遗留问题：轻载切重载仍存在瞬时掉压，属于硬 PFM 降低减载过压后的反向代价；后续若继续优化，应先评估输入限流余量、输出电容储能和欠压前馈，不建议马上改电流环频率。
- 保护链收口结论：第 1 项当前阶段完成。`DCDC_TEST_Driver.c` 的 PFM/硬 PFM 是控制性防过压，不写故障；`V_BUS_MAX_LINIT = 54V + 8V = 62V` 是 DCDC 输出硬过压，连续超过后 `DCDC_ForceShutdown(DCDC_ERR_OVER_V)` 关 PWM；`I_CRITICAL_LIMIT = 20A` 和 `V_IN_MIN_LIMIT = 12V` 是 DCDC 输入侧硬兜底；外层 `PileVoltTHMax/Min`、`PileCurrTHMax` 负责 DCDC 输入侧 50/58V、15.0/14.5V、14/15A 的报警/保护。
- UI/诊断收口结论：DCDC 内部故障写入 `g_sys_data.error_code`，再由 `SystemInterfaceSyncErrorCodes()` 映射到 `SYSTEM_FAULT_DCDC_*`，`modbus_registers.c` 通过 `REG_UI_DCDC_FAULT_CODE` 和 `REG_UI_CURRENT_FAULT_CODE` 上报；现场已经看到 DCDC 过压能显示并自动停机，说明 DCDC 故障可见性链路可用。
- 启动过程进展：`DCDC_Start()` 已经在启动前同步目标、刷新 ADC、清 PID/LEB/PFM/DCM trim/duty 记忆；`SYS_STARTUP` 用软目标爬坡和启动功率限流，满足连续确认后进入 `SYS_RUN_CV` 或 `SYS_RUN_CC`。2026-05-27 新增电堆友好启动功率爬坡和 STARTUP 硬 PFM；最新电堆测试显示 23Ω 直接启动卡约 `40V/1.6A`，但先用 33Ω 升到 48V 后再降负载可运行到约 `13Ω/170W`，因此启动功率放开逻辑改为同时看 Vin 绝对安全线和输出是否追上软目标，待复测通过后再把第 3 项重新勾选完成。
- 输入恒流收口结论：第 4 项当前阶段完成。`TargetCurrent -> DCDC_SetTargets() -> gDcdcRequestedInputCurrentLimit -> gDcdcInputCurrentLimit` 作为唯一输入限流链路；启动阶段临时用 `min(TargetCurrent, gDcdcStartupInputPowerLimitW / Vin)`，其中启动功率上限从 `24W` 起步并按输入电压状态放开，运行态回到 UI 设置限流。过压快降流和欠压快升流参数当前冻结，不再重复回头确认“谁是限流值”。
- 输出恒压收口结论：第 5 项当前阶段完成。电压环仍保持原 `Kp/Ki`，只把积分下限从 `-2.0f` 收紧为 `0.0f`，原因是电压环输出为输入电流目标，负积分没有物理意义且会拖慢轻载切重载恢复。最新复测 CSV `C:\Users\qianjin.chen\Downloads\NTP012_run_20260525_151442.csv` 显示 `dcdc_fault_code = 0`、输出最高约 `56.1V`；SWO 中 `vpi10` 积分最小值为 0，PFM/硬 PFM 仍正常介入。

不要一上来重构大架构，也不要先盲目提高过压/过流阈值。

## 2. 本次重新分析读过的关键文件

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.h`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\ADC_Driver.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\ADC_Driver.h`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\adc.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\tim.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\dcConfig.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\modbus_registers.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\host_handle.c`（遗留参考，后续计划移除，不作为当前 DCDC 目标来源设计依据）
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\flash_helper.c`（遗留参考，后续计划移除，不作为当前 DCDC 目标来源设计依据）
- 对比文件：
  - `E:\NTP012\AITEST\AUI_2026_03_11\AUI\HAL\DCDC_TEST_Driver.c`
  - `E:\NTP012\AITEST\dada\AUI_2026_03_04_DCM\AUI\HAL\DCDC_TEST_Driver.c`

## 3. 当前 DCDC 控制链路

当前真实 DCDC 主控入口是：

```text
sys_ctrl.c
  -> DCDC_Start()
  -> 启动 TIM3 PWM 和 TIM5 中断
  -> dcConfig.c 的 USER_TIM5_PeriodElapsedCallback()
  -> DCDC_Control_ISR()
  -> ADC_Process_DCDC_FastData()
  -> 电压外环 / 电流内环 / DCM 分支
  -> __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, duty * 279)
```

几个关键点：

- TIM5 周期：`Prescaler = 83`，`Period = 99`，约 10kHz。
- 电压环：`VOLT_LOOP_DIV = 20`，约 500Hz。
- 电流环：`CURRENT_LOOP_DIV = 1`，约 10kHz。
- PWM：TIM3 CH3，当前按 `279` 作为周期换算 compare。
- ADC2：连续转换 + DMA，不由 PWM 或 TIM 触发。

## 4. 全文件主要缺陷清单

### 4.1 ADC 采样不可信

现状：

```text
ADC2:
ContinuousConvMode = ENABLE
ExternalTrigConvEdge = NONE
ExternalTrigConv = SOFTWARE_START
DMAContinuousRequests = ENABLE
```

`DCDC_Control_ISR()` 里调用 `ADC_Process_DCDC_FastData()`，只是读取 DMA 里的最新值。

问题：

- ADC 采样点没有避开 MOS 开关瞬间。
- 输入电流可能采到尖峰。
- 电流尖峰会影响过流保护、CC/CV 切换、电流环 PID。

优化建议：

- 短期先做“电流样本可信化”，不要直接改 PWM/ADC 大时序。
- 区分 `rawCurrent` 和 `ctrlCurrent`。
- `rawCurrent` 用于观察和硬保护连续计数。
- `ctrlCurrent` 用于电流环、CC/CV 判断、DCM 判断。
- 加局部 LEB 和尖峰剔除，避免单点尖峰直接进入控制环。

优先级：P0。

### 4.2 LEB 应保留，但不能恢复旧版整 ISR return

现状：

- `skip_cnt` 变量还在。
- PWM 更新后仍然 `skip_cnt = 2`。
- 但 `skip_cnt > 0` 的处理被注释了。
- 编译日志里也出现过 `skip_cnt was set but never used`。

旧版逻辑：

```text
if (skip_cnt > 0)
{
    skip_cnt--;
    return;
}
```

问题：

- 这样会跳过整个 DCDC 控制 ISR。
- 会跳过 ADC 处理、电压环、电流环、PWM 更新。
- 等效降低控制频率，频率和响应都会被破坏。

建议：

- 保留 LEB 思想。
- 不 return 整个 ISR。
- 只在 `skip_cnt > 0` 时屏蔽当前输入电流样本。
- 局部消隐期间，电流环使用上一帧可信电流。

优先级：P0。

### 4.3 目标电压来源没有统一

当前同时存在：

```text
DCDC_DEFAULT_TARGET_VOLTAGE_V = 48.0f
DCDC_TARGET_VOLTAGE_MAX_V = 54.0f
V_BUS_MAX_LINIT = DCDC_TARGET_VOLTAGE_MAX_V + 8.0f
gDcdcTargetVoltage = DCDC_DEFAULT_TARGET_VOLTAGE_V
gDcdcRequestedTargetVoltage
TargetVoltage
g_sys_data.target_v
```

问题：

- `gDcdcTargetVoltage` 用于电压误差。
- `V_BUS_TARGET` 用于启动完成判断和前馈目标。
- `TargetVoltage` 当前主要由 `modbus_registers.c` 写入；`host_handle.c`、`flash_helper.c` 属于待移除遗留入口，不作为后续 DCDC 目标来源设计依据。
- 当前已在 `DCDC_TEST_Driver.c` 内增加 `DCDC_SetTargets()` 和 `DCDC_UpdateRunTargets()`：外部先写请求值，再由DCDC内部同步到 `gDcdcTargetVoltage`，但还需要现场验证大跨度设置和启动切换。

风险：

- UI 显示或上位机写了 48V，但 DCDC 内部某些逻辑仍按 38V 宏运行。
- 启动判断、前馈、电压环可能不一致。
- 排查现场问题时会出现“我设置了目标，但控制不像按这个目标跑”的现象。

建议：

- 明确唯一外部设置接口：`DCDC_SetTargets(targetVoltage, inputCurrentLimit)`。
- DCDC 专题以 `DCDC_TEST_Driver.c` 的控制需求为主，CAN/Flash/UI 只负责调用 `DCDC_SetTargets()` 提交请求，不直接决定 DCDC 内部控制策略。
- 请求目标已开始在 DCDC 内部经过本板子的安全限幅和变化率限制后，再同步为 DCDC 运行目标。
- `V_BUS_TARGET` 只保留为历史默认目标别名，默认目标实际命名为 `DCDC_DEFAULT_TARGET_VOLTAGE_V`，不参与运行时动态计算。
- 启动完成判断、前馈、电压环全部使用同一个运行目标。

优先级：P1。

### 4.4 输入电流目标来源没有统一

当前同时存在：

```text
gDcdcInputCurrentLimit = 8.0f
gDcdcRequestedInputCurrentLimit
TargetCurrent
g_sys_data.target_i_lim
I_MAX_LIMIT = 14.0f
I_CRITICAL_LIMIT = 20.0f
```

问题：

- `TargetCurrent` 当前主要由 `modbus_registers.c` 写入；`host_handle.c`、`flash_helper.c` 属于待移除遗留入口，不作为后续 DCDC 输入限流来源设计依据。
- DCDC 主控主要用 `gDcdcInputCurrentLimit`。
- 当前已在 `DCDC_TEST_Driver.c` 内增加 `DCDC_SetTargets()` 和 `DCDC_UpdateRunTargets()`，从外部请求同步到 `gDcdcInputCurrentLimit`，运行中按斜率变化。
- 当前已增加启动有效限流：`SYS_STARTUP` 阶段使用 `min(gDcdcInputCurrentLimit, gDcdcStartupInputPowerLimitW / DCDC_Voltage_IN)`，其中 `gDcdcStartupInputPowerLimitW` 从 `24W` 起步，随输入电压稳定程度逐步放开到最大 `160W`；运行阶段仍恢复使用 `gDcdcInputCurrentLimit`。
- `i_ref_target` 在启动阶段被限制到启动有效限流，运行阶段被限制到 `gDcdcInputCurrentLimit`。
- `i_ref_ramped` 又被限制到 `I_MAX_LIMIT`。

风险：

- 这类问题之前已经定位过：以前能跑更高功率，主要和输入限流/可用输入功率有关，后续已经解决。
- 这里不再把“功率上不去”列为当前未解决缺陷，只保留目标来源一致性检查。
- 如果后续重新调输入恒流，仍要确认 `TargetCurrent` 是否真的同步到了 `gDcdcInputCurrentLimit`，避免现场设置值和控制值不一致。

建议：

- 明确唯一外部设置接口：`DCDC_SetTargets(targetVoltage, inputCurrentLimit)`。
- DCDC 专题以 `DCDC_TEST_Driver.c` 的输入恒流控制需求为主，CAN/Flash/UI 只负责调用接口提交请求，不直接决定内部限流策略。
- 请求限流已开始在 DCDC 内部经过本板子的安全限幅和变化率限制后，再同步为 DCDC 输入电流运行目标。
- `gDcdcInputCurrentLimit` 是运行目标，`I_MAX_LIMIT` 是软件最大限幅，`I_CRITICAL_LIMIT` 是硬兜底，三者不能混用。

优先级：P1。

### 4.5 启动 duty 限速逻辑写反

现状逻辑类似：

```text
if (system_state != SYS_STARTUP)
{
    if (system_state == SYS_STARTUP)
    {
        duty_delta = 0.00005f;
    }
}
```

问题：

- 内层 `SYS_STARTUP` 分支永远进不去。
- 启动阶段本来想更慢地限制 duty，实际没有生效。

风险：

- 48V 启动更容易失败。
- 输入电流瞬间跳变更大。
- 输出电压更容易过冲或掉压。

建议：

- 先单独修这个分支。
- 不改大结构，只让 `SYS_STARTUP` 能拿到自己的 `duty_delta`。
- 修完只验证 `duty_cycle` 和 PWM 输出是否平滑。

优先级：P0。

2026-05-21 更新：

- 已做临时修正：启动阶段 duty 上升限速单独处理，避免启动时加能量过快。
- 同时放开启动阶段 duty 下降限速，避免 DCM 过压反馈被限速挡住。
- 2026-05-24 已补启动状态切换小步方案：启动进入 `SYS_RUN_CV` 需要软目标到位、输出接近目标并连续确认；带载启动进入 `SYS_RUN_CC` 需要连续贴近最终输入限流。
- 当前补丁只整理状态切换，不大改控制器；下一步看现场日志确认 `SYS_STARTUP -> SYS_RUN_CV / SYS_RUN_CC` 的切换时机是否符合预期。

### 4.6 启动目标电压爬坡和注释不一致

现状：

```text
v_ref_soft += 0.05f;
```

电压环约 500Hz，所以 0.05V 每 2ms，约等于 25V/s。

问题：

- 注释写的是“每 10ms 增加 0.5V”，实际不是。
- 旧版本中这个值有 0.25f、0.5f，不同版本差异很大。

风险：

- 调启动时容易误判斜率。
- 48V 启动时，目标爬升速度、输入限流和 duty 限速不匹配。

建议：

- 把启动电压爬坡做成明确宏，例如 `DCDC_SOFT_START_V_STEP`。
- 注释写清楚基于 500Hz 电压环计算出来的 V/s。
- 先不要追求快，先保证输入电流不突跳。

优先级：P1。

### 4.7 PID 积分分离实际没有启用

现状：

代码里有积分分离说明：

```text
限流模式下停止积分
误差超过阈值时停止积分
```

但真正让 `enable_integral = false` 的语句被注释了。

问题：

- 电压误差大时仍然积分。
- 限流模式下电压环仍可能累积积分。

风险：

- 退出限流或负载变化时容易过冲。
- 轻载高于目标时，积分释放慢。

建议：

- 先不要大改 PID。
- 第一版只恢复最保守的积分冻结：
  - `SYS_RUN_CC` 冻结电压环积分。
  - `fabsf(voltage_error) >= V_ERR_THRESHOLD` 时冻结电压环积分。
- 验证过冲是否改善。

优先级：P1。

### 4.8 CV/CC 切换缺少迟滞和去抖

现状：

```text
i_ref_target >= gDcdcInputCurrentLimit || i_input >= gDcdcInputCurrentLimit
```

问题：

- 直接用当前 `i_input` 判断。
- `i_input` 又容易受到 ADC 尖峰影响。
- 没有进入/退出迟滞。
- 没有连续计数。

风险：

- `SYS_RUN_CV` 和 `SYS_RUN_CC` 来回跳。
- duty 抖动。
- 输入电流和输出电压都不稳。

建议：

- CC 进入条件用控制用电流 `ctrlCurrent`。
- 进入 CC 和退出 CC 使用不同阈值，例如进入 100%，退出 90%。
- 加 2 到 5 次连续计数。
- 模式切换时记录原因，方便现场看。

优先级：P1。

### 4.9 DCM 轻载分支反馈太弱

现状：

```text
duty_cycle = duty_ff + dcm_correction;
dcm_correction = i_ref_ramped * 0.004f;
```

问题：

- DCM 分支主要靠前馈和电流参考修正。
- 输出电压高于目标时，没有足够直接的降 duty 动作。
- 旧 `ff/fb` 全局调试变量已删除；DCM 诊断改看 `dcm10k` 里的 trim、overV、correction。

风险：

- 轻载下 38V 目标可能跑到 42V。
- DCM/CCM 切换时电流环积分被强行同步为 `dcm_correction`，切回 CCM 可能有台阶。

建议：

- DCM 里加入弱电压反馈。
- 当 `Vout > target` 时，按很小比例下调 duty。
- 先只处理“输出高于目标”的方向，避免引入复杂振荡。
- DCM 下也单独输出调试量，例如 `dcm_correction`、`dcm_voltage_trim`。

优先级：P1。

2026-05-21 更新：

- 已验证：轻载 DCM 分支如果只用 `duty_ff + dcm_correction`，输出电压会随负载变轻而偏高。
- 已加入小步验证补丁：当 `Vout > target + deadband` 时，用 `dcmVoltageTrim` 扣减 duty。
- 实测调参结论：`DCDC_DCM_OV_TRIM_MAX = 0.18f` 会引发过流风险，当前不建议继续增大；`0.16f` 附近作为当前安全基线。
- 已关闭慢速累加 trim，避免启动和快切过程引入新的过流/过压耦合。
- 后续不要继续把所有问题都归到 DCM，23Ω/33Ω/43Ω 快切更多是 `i_ref_ramped` 升降速度和状态切换问题。

### 4.10 DCM 判定阈值已提取为宏

原始现状：

```text
#define I_DCM_BOUNDARY 3.0f

if (i_input < 3.0f && duty_cycle < (duty_ff + 0.01f))
else if (i_input > 4.0f)
```

2026-05-27 已处理：

- 未使用的 `I_DCM_BOUNDARY` 已删除，避免误以为代码正在使用该宏。
- 实际 DCM 判定里的 `3.0A`、`4.0A`、`0.01 duty` 已分别提取为 `DCDC_DCM_ENTER_CURRENT_A`、`DCDC_DCM_EXIT_CURRENT_A`、`DCDC_DCM_DUTY_FF_MARGIN`，数值保持不变。

风险：

- 后续调阈值容易漏改。
- 不利于评审和现场解释。

建议：

- 提取成明确宏：
  - `DCDC_DCM_ENTER_CURRENT_A`
  - `DCDC_DCM_EXIT_CURRENT_A`
  - `DCDC_DCM_DUTY_MARGIN`

优先级：P2。

### 4.11 输入电压跌落补偿方向需要复核

现状：

```text
v_input_change = v_input - v_in_previous;
duty_ff += VOLT_DROP_COMP * v_input_change;
```

问题：

- 如果输入电压下降，`v_input_change` 是负值。
- 当前补偿会让 `duty_ff` 下降。
- 但 Boost 在输入电压下降时，通常需要更高 duty 才能维持输出。

注意：

- 基础前馈 `1 - Vin/Vtarget` 已经会随 Vin 下降自动增大。
- 这里的动态补偿到底是抑制扰动还是补偿跌落，需要现场波形确认。

建议：

- 先记录 `v_input_change`、`duty_ff`、`duty_cycle`。
- 如果确认输入跌落时输出也掉压，再评估是否调整补偿符号或直接取消动态补偿。

优先级：P2。

### 4.12 duty 限幅和 TIM 周期可读性

原始现状：

```text
DUTY_MAX = 0.75f
DUTY_MIN = 0.05f
__HAL_TIM_SET_COMPARE(..., duty_cycle * 279.0f)
```

2026-05-27 已处理：

- `DUTY_MAX` 注释已修正为 0.75，不再写 85%。
- `279.0f` 已改为从 TIM3 当前 ARR 读取，不再在 DCDC 控制里写死 CubeMX 生成值。

剩余问题：

- 停机过程中如果还没有进入 `DCDC_Stop()`，`DUTY_MIN = 0.05f` 可能让 duty 不容易真正降到 0。

建议：

- 把 `279.0f` 提取为 `DCDC_PWM_PERIOD_TICKS`。
- 修正 `DUTY_MAX` 注释。
- 停机分支允许 duty 降到 0，或者明确说明为什么必须保留 5%。

优先级：P2。

### 4.13 保护计数注释和实际时间不一致

现状：

- 过流 `> 15` 次，TIM5 10kHz，约 1.6ms。
- 过压 `> 15` 次，约 1.6ms。
- 欠压 `> 50` 次，约 5.1ms。
- 代码注释多处写“连续 5ms”。

问题：

- 注释误导调试。
- 现场说“为什么这么快关断”时不好解释。

建议：

- 把保护计数提成宏：
  - `DCDC_OVER_CURRENT_TRIP_TICKS`
  - `DCDC_OVER_VOLTAGE_TRIP_TICKS`
  - `DCDC_UNDER_VOLTAGE_TRIP_TICKS`
- 注释写清楚基于 10kHz ISR 的实际时间。

优先级：P1。

### 4.14 保护计数器没有统一复位入口

现状：

`over_current_cnt`、`over_voltage_cnt`、`undervolt_cnt` 是 ISR 内部静态变量。

问题：

- `DCDC_Stop()`、`DCDC_Start()`、`DCDC_ForceShutdown()` 没有统一清这些计数。
- 大多数情况下会在下一次正常采样时清零，但状态切换边界不够干净。

建议：

- 把保护计数器移到文件静态全局。
- 增加一个内部复位函数，例如 `DCDC_ResetProtectionCounters()`。
- 在 `DCDC_Start()`、`DCDC_Stop()`、`DCDC_ForceShutdown()` 中调用。

优先级：P2。

### 4.15 启动 PWM 顺序可以更保守

原始现状：

```text
HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
__HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);
```

风险：

- 正常情况下 `DCDC_Stop()` 已经把 compare 清 0，问题不一定出现。
- 但更保守的电源控制写法应先清 compare，再启动 PWM，避免残留 CCR 产生一个意外脉冲。

建议：

```text
先 __HAL_TIM_SET_COMPARE(..., 0)
再 HAL_TIM_PWM_Start(...)
```

当前状态：

- 2026-05-26 已按建议修改为先清 CCR 再启动 PWM。
- 默认启动、停机后启动、复位后启动复测无异常。

优先级：P2，当前阶段已完成。

### 4.16 `DCDC_Stop()` 没有完整清运行状态

现状：

`DCDC_Stop()` 清了：

- `system_state`
- PWM compare
- PID 积分
- `i_ref_target`
- `duty_cycle`

但没有明显清：

- `i_ref_ramped`
- `v_ref_soft`
- `skip_cnt`
- 保护计数器
- `g_sys_data.is_running`
- DCM 状态

风险：

- 下一次启动会带入部分旧状态。
- UI/诊断看到的运行状态可能不够准确。

建议：

- 增加一个内部运行状态复位函数。
- 只清 DCDC_TEST_Driver.c 自己拥有的状态。
- 不跨模块乱清外部状态。

优先级：P2。

### 4.17 DCDC 内部运行条件判断被注释

现状：

代码里有一段运行条件：

```text
if (!g_sys_data.enable_cmd || g_sys_data.error_code != DCDC_OK)
{
    PWM_Disable();
    g_sys_data.is_running = false;
    return;
}
```

但整段被注释。

风险：

- DCDC 主控和系统状态机之间的使能关系不够清楚。
- `DCDC_ForceShutdown()` 会写 `enable_cmd = false`，但 ISR 里没有真正用它作为运行门控。

建议：

- 先不要直接恢复这段。
- 先确认当前项目到底以 `System_Start/dcdc_start` 为主，还是以 `g_sys_data.enable_cmd` 为主。
- 后续只能保留一个权威使能入口。

优先级：P2。

### 4.18 `update_system_data()` 在 DCDC ISR 里调用

原始现状：

`DCDC_Control_ISR()` 每 20 次调用一次 `update_system_data()`，约 500Hz。

2026-05-27 已处理：`DCDC_TEST_Driver.c` 已删除该调用，`update_system_data()` 保留在 `main.c` 主循环路径，由低频/主循环侧继续刷新 UI/Modbus 缓存。

问题：

- 这是 UI/Modbus 实时缓存刷新函数，不是 DCDC 闭环必须逻辑。
- 目前可能还能跑，但把通信/UI缓存耦合进高频控制 ISR，不利于后续维护。

建议：

- 短期不动，避免影响现有 UI 显示。
- 中期移到低频主循环或 10ms 任务。
- DCDC ISR 只更新闭环控制和必要诊断快照。

优先级：P3。

### 4.19 ISR 里使用 `fabs`，会引入 double 路径

现状：

代码使用 `fabs(voltage_error)`。

构建 map 里能看到 double 转换相关调用。

建议：

- 后续改为 `fabsf()`。
- 这属于小优化，不是当前功率问题主因。

优先级：P3。

### 4.20 头文件声明了未实现接口

`DCDC_TEST_Driver.h` 声明了：

```text
DCDC_Status_STARTUP_Set()
DCDC_SetVoltageLoopParams()
DCDC_SetCurrentLoopParams()
```

但当前主文件没有实现。

风险：

- 后续线程可能误以为这些接口可用。
- 一旦外部调用会链接失败。

建议：

- 暂时不要新增功能。
- 后续要么补实现，要么删除声明。
- 如果补实现，必须先明确是否允许运行时改 PID。

优先级：P3。

### 4.21 项目里曾同时存在 `DCDC_Driver.c` 和 `DCDC_TEST_Driver.c`

原始现状：

- Keil 工程里两个文件都参与编译。
- 真实运行入口是 `DCDC_TEST_Driver.c` 的 `DCDC_Control_ISR()`。
- `DCDC_Driver.c` 里有历史控制函数，容易误导。

2026-05-27 已处理：

- 用户确认 `DCDC_Driver.c/h` 是老代码后，已删除历史 `DCDC_Driver.c/h`。
- 当前 DCDC 主控只看 `DCDC_TEST_Driver.c/h` 和 TIM5 调用链。
- Keil 工程当前引用的是 `DCDC_TEST_Driver.c`。
- 后续架构线程如果要整理，只做标注，不做大清理。

优先级：P3。

## 5. 与历史版本对比的关键点

### 当前版本

```text
DCDC_DEFAULT_TARGET_VOLTAGE_V = 48.0f
DCDC_TARGET_VOLTAGE_MAX_V = 54.0f
V_BUS_MAX_LINIT = DCDC_TARGET_VOLTAGE_MAX_V + 8.0f = 62.0f
I_MAX_LIMIT = 14.0f
gDcdcTargetVoltage = DCDC_DEFAULT_TARGET_VOLTAGE_V
gDcdcInputCurrentLimit = 8.0f
DCDC_SetTargets() 接收 TargetVoltage/TargetCurrent 请求，DCDC内部再限幅和变化率限制后同步到运行目标
LEB 只屏蔽控制用电流样本，不再 return 整个 ISR
ADC_Process_DCDC_FastData()
v_ref_soft += 0.05f
duty 限速已按启动/运行/停机分开处理
```

### 2026-03-11 版本

```text
V_ = 38.0f
V_BUS_MAX_LINIT = V_ + 10.0f
I_MAX_LIMIT = 14.0f
I_IN_ELECTRICITY = 6.0f
旧 LEB 整 ISR return 生效
ADC_Process_ALLData()
v_ref_soft += 0.25f
duty_delta = 0.0001f
```

### 2026-03-04 DCM 版本

```text
V_ = 48.0f
V_BUS_MAX_LINIT = V_ + 10.0f
I_MAX_LIMIT = 15.0f
I_IN_ELECTRICITY = 16.0f
旧 LEB 整 ISR return 生效
ADC_Process_ALLData()
v_ref_soft += 0.5f
duty_delta = 0.0001f
```

结论：

- 以前能跑到更高功率，不能只看 LEB。
- 旧 03-04 版本的输入电流目标和最大限流明显更高。
- “220W/280W 差异”后续已确认主要和输入限流/输入可用功率有关，当前不再作为待解决 DCDC 缺陷。
- 这部分对比保留的意义是：后续调参时必须同时记录输入限流、输入功率和输出功率，避免把物理功率限制误判成控制算法问题。
- 当前版本的 LEB 注释掉后，控制频率恢复了，但采样尖峰直接进入控制环，这是新的不稳定来源。

## 6. 推荐优化优先级

### P0：先保证能看清、不会误判

目标：现场调试先知道是采样问题、目标问题、启动问题，还是保护问题。

清单：

- Watch 关键变量。
- 补充低频 SWO 诊断，不在 10kHz ISR 里连续打印。
- 明确当前运行目标电压和输入限流实际值。
- 加局部 LEB 或电流尖峰剔除，让控制用电流可信。
- 修启动 duty 限速分支。

建议记录变量：

```text
DCDC_Voltage_IN
DCDC_Current_IN
DCDC_Voltage_OUT
DCDC_Current_OUT
system_state
g_sys_data.error_code
g_sys_data.active_error_code
g_sys_data.is_dcm
gDcdcTargetVoltage
gDcdcInputCurrentLimit
TargetVoltage
TargetCurrent
i_ref_target
i_ref_ramped
duty_cycle
gDcmVoltageTrimDbg
gDcmOverVoltageDbg
gDcmCorrectionDbg
```

### P1：解决最影响稳定性的控制问题

清单：

- 统一目标电压来源。
- 统一输入限流来源。
- 恢复最保守的积分冻结。
- CC/CV 切换增加迟滞和连续计数。
- DCM 轻载增加弱电压反馈。
- 保护计数用宏定义并修正注释。

### P2：改善边界状态和可维护性

清单：

- 保护计数器统一复位。
- `DCDC_Stop()` 完整清 DCDC 内部状态。
- 启动 PWM 先清 CCR 再启动。
- 去掉 DCM 魔法值。
- 把 `279.0f` 提取成 PWM 周期宏。
- 评估输入电压动态补偿符号。

### P3：后续架构清理

清单：

- `update_system_data()` 从 DCDC ISR 移到低频任务。
- `fabs` 改 `fabsf`。
- 清理未实现头文件接口。
- 历史 `DCDC_Driver.c/h` 已删除，避免误改。
- 评估 PWM 同步 ADC，但不要第一步就做。

## 7. ADC 采样优化路线

### 方案 1：短期推荐，软件局部消隐和去尖峰

做法：

- ADC2 先保持现状。
- DCDC ISR 每次仍读取 ADC。
- 如果 `skip_cnt > 0`，当前输入电流样本不进入控制环。
- 如果电流样本跳变超过合理阈值，先判为可疑样本。
- 控制环使用上一帧可信电流。
- 硬保护使用连续计数，不被单点尖峰触发。

优点：

- 修改小。
- 风险低。
- 不改底层 ADC/PWM 时序。
- 适合当前先把板子调稳。

### 方案 2：中期，PWM 同步 ADC

做法：

- ADC2 改成定时器触发。
- 触发点选在 MOS 开关噪声较小的位置。
- 用示波器确认 PWM 边沿、电流采样波形、ADC 触发点。

风险：

- 需要确认 STM32F407 ADC2 支持的具体 TIM 触发源。
- 需要处理启动前 ADC 如何工作。
- 如果为了采 ADC 让 PWM 定时器提前运行，要严格保证 PWM 输出脚不会误出脉冲。

当前结论：

```text
先做方案 1。
方案 2 等控制稳定后再评估。
```

## 8. 输入恒流、输出恒压的验证方式

当前控制更接近：

```text
输出电压优先生成输入电流目标
输入电流目标再通过电流环限制
```

不能要求：

```text
输入电流永远固定
输出电压也永远固定
负载还随便变化
```

判断时必须看功率：

```text
输入功率 = Vin * Iin
输出功率 = Vout * Iout
输出功率 <= 输入功率 * 效率
```

测试方法：

- 先设 38V，轻载，输入限流 3A。
- 再设 5A、8A、10A、14A。
- 每档记录输入功率和输出功率。
- 如果输入功率不够，输出电压掉下来是正常物理结果，不是代码错误。
- 如果输入功率够，但输出稳不住，才看控制问题。

## 9. 建议现场测试顺序

### 第一步：确认目标是否真的进入 DCDC

看：

```text
TargetVoltage
TargetCurrent
gDcdcTargetVoltage
gDcdcInputCurrentLimit
```

判断：

- 设置 38V，看这几个变量是否一致。
- 设置 48V，再看是否一致。
- 设置输入限流 6A、10A、14A，看 `gDcdcInputCurrentLimit` 是否变化。

### 第二步：确认采样是否有尖峰

看：

```text
DCDC_Current_IN
i_ref_ramped
duty_cycle
system_state
```

判断：

- 如果 `DCDC_Current_IN` 单点跳很高，而电源显示没有对应变化，优先怀疑采样噪声。
- 如果 `system_state` 在 CV/CC 间跳，优先怀疑电流样本噪声和缺少迟滞。

### 第三步：低目标低功率启动

条件：

```text
Vin = 24V
Vout target = 38V
输入限流 = 3A 或 5A
负载先用轻载
```

看：

- 启动是否失败。
- duty 是否平滑上升。
- 输入电流是否突跳。
- 输出电压是否明显过冲。

### 第四步：提高输入限流

条件：

```text
Vin = 24V
Vout target = 38V
输入限流 = 8A / 10A / 14A
```

看：

- 输入电流能否限制住。
- 输出电压能否按功率关系上升。
- 是否误触发内部过流或外层保护。

### 第五步：提高到 48V

条件：

```text
Vin = 24V
Vout target = 48V
先轻载
再逐步加负载
```

看：

- 48V 启动是否稳定。
- 输入电流是否被拉垮。
- 输出是否过冲或掉压。

## 10. 给底层架构线程的提示词

下面这段可以直接复制给负责底层整体架构的线程。

```text
你现在接手 NTP012_mini 项目的 DCDC 底层优化任务。

硬约束：
- 只分析和优化底层嵌入式代码，不修改前端 UI。
- 真实 DCDC 主控文件是：
  E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.c
- DCDC_TEST_Driver.c 是高风险电源控制文件，不能大改，不能无关重构。
- 所有 .c/.h 修改必须符合嵌入式 C 约束：UTF-8、中文注释、固定宽度整数、避免魔法值、状态一致性、空指针/边界检查。
- 修改 DCDC_TEST_Driver.c 前，先输出补丁方案和代码片段给我审核。

请先完整阅读这些文件：
- HAL\DCDC_TEST_Driver.c
- HAL\DCDC_TEST_Driver.h
- HAL\ADC_Driver.c
- HAL\ADC_Driver.h
- Core\Src\adc.c
- Core\Src\tim.c
- Core\Src\dcConfig.c
- Core\Src\sys_ctrl.c
- Core\Src\modbus_registers.c

只作为遗留参考、不要围绕它们做适配：
- Core\Src\host_handle.c：里面大量控制命令和参数来自旧工程，后续计划移除/重写。
- Core\Src\flash_helper.c：里面大量保存参数来自旧工程，后续计划移除/重写。

当前已知事实：
1. TIM5 10kHz 调用 DCDC_Control_ISR()。
2. ADC2 是连续转换 + DMA，不和 PWM 相位同步。
3. DCDC_Control_ISR() 读取 ADC_Process_DCDC_FastData() 的最新 DMA 值。
4. skip_cnt 仍在 PWM 更新后置 2，但 LEB 处理被注释，编译有 set but never used 风险。
5. 旧版 LEB 是 skip_cnt > 0 时 return 整个 ISR，不建议直接恢复，因为会降低实际控制频率。
6. 当前存在多个目标来源：
   - V_BUS_TARGET
   - gDcdcTargetVoltage
   - TargetVoltage
   - TargetCurrent
   - gDcdcInputCurrentLimit
   - I_MAX_LIMIT
7. 最新决策：外部只暴露 `DCDC_SetTargets(targetVoltage, inputCurrentLimit)` 一个目标设置接口；当前有效调用点主要是 `modbus_registers.c`，`host_handle.c` 和 `flash_helper.c` 是待移除遗留逻辑，不作为当前 DCDC 设计依据。
8. 启动 duty 限速逻辑曾经写反，当前已做临时修正；2026-05-24 已补 `SYS_STARTUP -> SYS_RUN_CV / SYS_RUN_CC` 连续确认逻辑，待现场验证切换时机。
9. DCM 轻载分支曾经主要是 duty_ff + dcm_correction，输出高于目标时缺少足够电压反馈；当前已用 `dcmVoltageTrim` 初步验证并改善轻载偏高。
10. CV/CC 切换直接用 i_input，没有迟滞和连续计数，容易被采样尖峰影响。
11. 输入电压动态补偿 duty_ff += VOLT_DROP_COMP * v_input_change 的方向需要示波器和变量记录确认。
12. 保护计数注释和 10kHz 实际时间不一致，过流/过压 >15 次约 1.6ms，不是 5ms。
13. DCDC_Stop() 没有完整清 i_ref_ramped、v_ref_soft、skip_cnt、保护计数、g_sys_data.is_running、DCM 状态。
14. DCDC_Start() 已改成先清 compare 再启动 PWM，2026-05-26 默认启动、停机后启动、复位后启动复测无异常。
15. update_system_data() 在 DCDC ISR 内 500Hz 调用，中期建议移到低频任务。
16. DCDC_TEST_Driver.h 未实现接口已清理，历史 DCDC_Driver.c/h 已删除，当前只看 DCDC_TEST_Driver.c/h。
17. 2026-05-21 已增加负载快切验证补丁：输出过压时快速降低 `i_ref_ramped`，输出欠压且输入电流有余量时快速提高 `i_ref_ramped`。
18. 最新 23Ω/33Ω/43Ω 快切结果已明显改善：23Ω ↔ 33Ω 约 `47.35V ~ 50.15V`，33Ω ↔ 43Ω 约 `48V ~ 49V`。
19. SWO 在电压波动时容易断连，现场验证优先看串口 CSV，例如 `C:\Users\qianjin.chen\Downloads\NTP012_run_*.csv`。

请按优先级给出小步补丁方案：

P0：
- 增加可观测性，低频记录 DCDC 关键变量，不在 10kHz ISR 里连续 SWO 打印。
- 实现局部 LEB/电流样本去尖峰：不 return 整个 ISR，只让电流环和模式判断使用可信电流。
- 验证启动状态机：带载启动碰到最终输入限流时应能进入 `SYS_RUN_CC`，输出接近目标且电流较低时进入 `SYS_RUN_CV`。

P1：
- 统一目标电压来源：外部调用 `DCDC_SetTargets()` 提交请求，DCDC 内部限幅后同步为运行目标，让启动、前馈、电压环用同一个运行目标。
- 统一输入限流来源：外部调用 `DCDC_SetTargets()` 提交请求，DCDC 内部限幅后同步为输入电流运行目标。
- 恢复保守积分冻结，防止限流和大误差时积分堆积。
- CC/CV 切换增加迟滞和连续计数。
- 保留当前 DCM 快速电压 trim 作为安全基线，后续只在明确复现新问题时再微调。
- 把保护计数提取成宏并修正注释。

P2：
- DCDC_Start 先清 CCR 再启动 PWM。
- DCDC_Stop 统一清 DCDC 内部运行状态。
- DCM 阈值、PWM 周期、保护 tick 去魔法值。
- 评估输入电压动态补偿符号。

P3：
- update_system_data 从 DCDC ISR 移到低频任务。
- fabs 改 fabsf。
- 清理未实现头文件接口或补实现。
- 历史 DCDC_Driver.c/h 已删除，后续只看 DCDC_TEST_Driver.c/h。

输出要求：
- 先给分析结论，不直接改代码。
- 每个修改点说明看哪里、为什么、改哪里、怎么验证。
- DCDC_TEST_Driver.c 的具体代码修改必须先给补丁片段审核。
- 不做大规模重构。
```

## 11. 当前不建议立刻做的事

- 不建议直接恢复旧版整 ISR return 的 LEB。
- 不建议直接把 ADC2 改成 PWM 触发。
- 不建议直接提高过压阈值来掩盖控制问题。
- 不建议直接大改 PID 架构。
- 不建议大规模整理工程文件。
- 不建议把 SWO 打印放进 10kHz ISR 连续输出。

## 12. 待确认点

- `gDcdcInputCurrentLimit` 现场 Watch 到底是多少。
- 验证 `DCDC_SetTargets()` 是否已经覆盖现场所有有效目标写入路径。
- 验证 `TargetVoltage/TargetCurrent` 经 `DCDC_SetTargets()` 后，是否正确进入 DCDC 请求目标。
- `V_BUS_TARGET` 后续是否只保留为默认值，不再参与运行时动态目标。
- 验证 `SYS_STARTUP -> SYS_RUN_CC / SYS_RUN_CV` 连续确认条件是否合适，重点看 48V/5A/23Ω 和 54V/10A/23Ω 的启动日志。
- ADC 电流尖峰相对 PWM 边沿的位置。
- 局部 LEB 消隐 1 个周期还是 2 个周期更合适。
- 48V 启动失败时，先触发的是输入电流、输出过压、输入欠压，还是 duty 爬升过快。
- DCM 模式后续不再看旧 `fb`，改看 `dcm10k` 相关诊断量。
- 输入电压动态补偿符号是否确实符合现场波形。
- 负载快切补丁当前参数是否作为长期基线：过压快降 `100A/s`、欠压快升 `20A/s`、触发死区均为 `2V`。

## 13. 最小可落地版本

2026-05-21 更新：LEB 局部处理、DCM 快速电压 trim、负载快切过压快降/欠压快升已经做过小步验证。下一版最小优化不要继续围绕 DCM 打转，建议收敛到“目标来源”和“启动状态机”。

如果只允许做下一版最小优化，建议只做这 3 件事：

```text
1. 明确 `gDcdcTargetVoltage` 和 `gDcdcInputCurrentLimit` 的运行来源。
2. 统一 `DCDC_SetTargets()` 到 DCDC 运行目标的同步路径。
3. 验证 SYS_STARTUP -> SYS_RUN_CV / SYS_RUN_CC 的状态切换条件。
```

这 3 件事对当前阶段最直接：

- 目标电压/目标电流来源不清楚，容易影响复现和后续调参。
- 带载启动时状态不清楚，容易把软启动、恒压、输入限流混在一起。
- 后续调 PI、CC/CV 切换和保护计数前，必须先知道 DCDC 到底按哪个目标运行。

其它优化可以排到第二版，避免一次改太多导致无法定位效果。
