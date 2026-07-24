# NTP012 mini DCDC 升压仿真方案（Simulink 2025，第一版）

## 1. 结论（先给结论）
本方案建议先做**平均 Boost 模型 + 离散控制器复刻**，控制周期按当前底层 `DCDC_TEST_Driver.c` 对齐（10kHz 中断、500Hz 电压环、10kHz 电流环）。  
第一版目标是：先验证控制策略（启动、CV/CC 切换、限流、保护、停机）是否与固件趋势一致，不追求开关纹波细节。

当前模型已同步底层 PFM 轻载跳脉冲逻辑，并把默认场景改成接近实测的 `Vin=19.6V / Target=54V / 轻载突变`。  
该模型目前可以观察“轻载过压后 PFM 介入”的趋势，但功率级仍是平均近似，raw 瞬时电流尖峰不能直接等同于 UI/SWO 看到的低频电流。

最近一次 R2025a 仿真结果：
1. `VOUT_MAX = 62.435V`
2. `VOUT_END = 59.761V`
3. `IIN_RAW_MAX = 49.076A`
4. `IIN_CTRL_1MS_AVG_MAX = 9.705A`
5. `PFM_FIRST_TIME = 1.2887s`
6. `PFM_ACTIVE_COUNT = 16872`

以上结果说明：PFM 已在模型中触发，但模型还没有校准到能代表真实板子的电流数值。

## 14. CSV_20260527 平均模型电流修正记录
测试记录来自：`C:\Users\qianjin.chen\Downloads\NTP012_run_20260527_195100.csv`

这次修正只改 MATLAB/Simulink 平均模型，不修改底层固件。  
问题现象：同一段 CSV 对齐仿真中，旧平均模型输入电流曾出现 `119A` 尖峰；用户已有开关级开环模型 `E:\NTP012\boost\boost.slx`，同类工况电流顶多约 `40A` 多，因此 `119A` 判断为平均功率级数值尖峰，不作为实物电流。

修正内容：
1. 在 `ntp012_init_params.m` 增加 `plantIinClampA = 45A`，作为平均模型物理上限。
2. 在 `ntp012_init_params.m` 增加 `plantIrefMarginA = 3A`，允许平均电流短时高于 `i_ref`，但不允许脱离控制器限流太远。
3. 在 `PlantAvg` 输入中增加上一拍 `i_ref`，用 `min(45A, i_ref + 3A)` 限制平均电感电流。
4. 同步更新教学版模型，让 `i_ref` 延迟一拍后进入 Boost 平均功率级。

验证结果：
1. CSV 前 3 秒实测：`Vout max = 48.400V`，`Iin max = 4.500A`
2. 修正后模型：`Vout max = 48.654V`，`Iin max = 5.886A`
3. 结论：平均模型电流尖峰已从 `119A` 收敛到接近实测量级；后续可继续用 SWO 的 duty / i_ref / PFM 日志做细调。

## 15. 2026-06-01 C 文件逻辑对齐记录
本次只同步 MATLAB/Simulink 模型，不修改底层 `DCDC_TEST_Driver.c`。

已补齐的 C 逻辑：
1. 输入电流控制滤波：同步 `DCDC_INPUT_CURRENT_CTRL_FILTER_ALPHA = 0.10`，滤波值只用于控制和状态判断。
2. STARTUP 退出确认：同步 `DCDC_STARTUP_CV_CONFIRM_COUNT = 5`、`DCDC_STARTUP_CC_CONFIRM_COUNT = 3`，不再满足一次条件就切状态。
3. RUN_CC / RUN_CV 滞回确认：同步 CC 进入/退出阈值、过压释放、进入确认 `3` 次、退出确认 `5` 次。
4. DCM 强制退出 CCM：同步 `i_ref_ramped > 3.5A` 且输出欠压 `>2V` 时退出 DCM。
5. 输入电压变化前馈：同步 `VOLT_DROP_COMP = 0.05`，用于 Vin 扰动时微调前馈 duty。

验证工况：
1. `Vin=19.6V / TargetV=48V / TargetCurrent=8A / Rload=500Ω`
   - 结果：最终 `RUN_CV`，故障 `0`，最大 `Vout=50.005V`，不会触发 62V 过压保护。
2. `Vin=15.5V / TargetV=48V / TargetCurrent=14A / Rload=10.8Ω`
   - 结果：仍在 `STARTUP`，故障 `0`，最终约 `Vout=40.9V`。
   - 原因：C 文件启动阶段仍有 `DCDC_STARTUP_INPUT_POWER_MAX_W = 160W` 封顶，模型与该逻辑一致。

## 12. PFM_001 实测对齐记录
测试记录来自：
1. CSV：`C:\Users\qianjin.chen\Downloads\NTP012_run_20260524_092304.csv`
2. SWO：`C:\Users\qianjin.chen\Desktop\swv.log`

实测条件：
1. `Vin` 设置约 `19.6V`
2. 目标输出 `54V`
3. 电子负载为 CR 定阻模式
4. 负载序列：`23Ω -> 33Ω -> 43Ω -> 53Ω -> 63Ω -> 73Ω -> 83Ω -> 93Ω -> 103Ω -> 113Ω -> 120Ω -> 220Ω`
5. 现场现象：未触发 DCDC 故障，PFM 有触发，最高输出约 `56.6V`

从 SWO 反查到的关键点：
1. `DCDC setT10 a=540 b=80`：首次进入 DCDC 的目标为 `54.0V / 8.0A`
2. `DCDC setT10 a=540 b=100`：后续目标限流被写成 `10.0A`
3. `DCDC pfm` 在日志中存在，说明新固件已经包含 PFM 打印
4. SWO 中 `vin10 c` 最高约 `57.0V`
5. `dcdc_fault_code` 始终为 `0`

注意：现场记录写的是 `TargetCurrent=5A`，但 SWO 进入 DCDC 的实际目标电流是 `8A -> 10A`。  
因此本模型校准时应优先相信 `DCDC setT10/lim10`，否则仿真会和实测输入功率能力对不上。

当前模型已经把默认场景改为 PFM_001 的压缩工况，并加入负载线性过渡；但模型仍明显高估第一次负载变轻时的过冲：
1. 模型最高约 `60.9V`
2. 实测最高约 `56.6~57.0V`
3. 模型启动阶段 raw 电流尖峰偏假，不能直接用于评价实物过流

结论：PFM_001 已证明底层 PFM 方向有效，实物没有过压保护；但 Simulink 平均功率级仍需继续校准，重点是负载减轻瞬间的能量释放和 DCM/CCM 平均模型切换。

## 13. PFM_002 1000Ω 实测对齐记录
测试记录来自：
1. CSV：`C:\Users\qianjin.chen\Downloads\NTP012_run_20260524_102951.csv`
2. SWO：`C:\Users\qianjin.chen\STMicroelectronics\STM32CubeProgrammer\SWV_Log\swv.log`

实测条件：
1. `Vin` 设置约 `19.6V`
2. 目标输出后续写入 `54V`
3. 目标输入限流后续写入 `10A`
4. 电子负载为 CR 定阻模式，已能稳定到 `1000Ω`

实测关键结果：
1. CSV 最高 `system_voltage_v = 59.3V`
2. SWO 最高 `vin10 c = 591`，即 `59.1V`
3. CSV 最大 `stack_current_a = 1.8A`
4. SWO 最大输入电流 `vin10 b = 18`，即 `1.8A`
5. `dcdc_fault_code = 0`
6. 普通 PFM 几乎全程 active：`DCDC pfm` active 约 `2170 / 2190`
7. 硬 PFM 已介入：`DCDC pfmHard` active 约 `686 / 2190`
8. 最高点附近硬 PFM active，例如 `DCDC pfmHard a=1 b=1 c=44`

当前模型同步项：
1. 普通 PFM 阈值更新为 `2V / 1V`
2. 增加硬 PFM 阈值 `5V / 2V`
3. 默认仿真场景改为 `PFM_002 1000Ω`
4. 增加 `sim_pfm_hard` 输出和统计

当前模型运行结果：
1. `VOUT_MAX = 54.381V`
2. `IIN_RAW_MAX = 5.358A`
3. `IIN_RAW_1MS_AVG_MAX = 1.916A`
4. `PFM_ACTIVE_COUNT = 0`
5. `PFM_HARD_ACTIVE_COUNT = 0`

对比结论：
1. 模型电流尖峰在 1000Ω 场景下已经不再离谱，电流问题比之前收敛。
2. 模型没有复现实测 `59V` 轻载上飘，因此也没有触发 PFM。
3. 下一步模型要补的不是继续调 PFM 阈值，而是补“极轻载下最小补能量、测量滞后或PWM脉冲等效能量”的功率级行为。

## 2. 本次读取的关键文件
1. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.c`
2. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\DCDC_TEST_Driver.h`
3. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\HAL\ADC_Driver.c`
4. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
5. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\dcConfig\inc\Sys_Config.h`
6. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Inc\sys_ctrl.h`
7. `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\dcConfig\inc\System_Data.h`

## 3. DCDC_TEST_Driver 控制流程整理（仿真要复刻的核心）
1. 初始化：`DCDC_System_Init()` 清状态、清 PID、关闭 PWM、同步目标。
2. 启动：`DCDC_Start()` 仅在 `SYS_IDLE` 生效；进入 `SYS_STARTUP`；`v_ref_soft` 从输入电压起爬。
3. ISR 主循环：`DCDC_Control_ISR()`（10kHz）
   - 快速采样：`ADC_Process_DCDC_FastData()`
   - 目标同步：`DCDC_UpdateRunTargets(false)`（目标电压/限流都带斜率）
   - 硬保护前置：输入过流、输出过压、输入欠压计数触发 `DCDC_ForceShutdown()`
   - 电压环：`VOLT_LOOP_DIV=20`，等效 500Hz，输出 `i_ref_target`
   - 启动态：`v_ref_soft` 斜坡；达到条件转 `SYS_RUN_CV`
   - CV/CC 切换：按 `i_ref_target` 与输入限流、实际输入电流比较
   - 电流环：`CURRENT_LOOP_DIV=1`，等效 10kHz，输出 duty
   - DCM 分支：轻载过压 trim（快速 + 慢速）
   - PFM 分支：恒压、DCM、低电流参考且 DCM trim 接近上限时，按 `2` 个周期跳脉冲、`1` 个周期输出的节奏降低极轻载平均输入能量
   - duty 限速与限幅：按启动/运行/停机不同斜率
4. 停机：
   - `DCDC_SoftStop()`：进 `SYS_STOPPING`，按斜率降流
   - `DCDC_Stop()`：立即到 `SYS_IDLE`，PWM=0，清积分
5. 故障码：
   - 内部原始码：`DCDC_Error_t`（`DCDC_OK/OVER_V/OVER_I/INPUT_UNDER_V/...`）
   - 外部系统在 `sys_ctrl.c` 做统一映射到 `SystemFaultCode_t` 与多 bitmask。

## 4. Simulink 模型架构（第一版）
顶层建议 4 个子系统，最小可验证：

1. `Plant_Boost_Avg`
   - 平均模型状态：`iL`, `vCout`（可选再加 `vCin`）
   - 输入：`Vin`, `Duty`, `Rload`
   - 输出：`Vout`, `Iin`, `Iout`

2. `Meas_ADC_Emu`
   - 采样比例（先按当前固件比例）
   - 一阶滤波/采样延迟
   - 输出给控制器：`V_in_meas`, `V_out_meas`, `I_in_meas`, `I_out_meas`

3. `Ctrl_DCDC_Discrete`
   - 复刻 `DCDC_Control_ISR()` 的离散逻辑
   - 包括：状态机、软启动、CV/CC、电流斜坡、DCM 轻载 trim、PFM 跳脉冲、duty 限幅、保护关断
   - 输出：`Duty_cmd`, `state`, `dcdc_error`, `is_dcm`, `i_ref`, `pfm_active`

4. `Scenario_Manager`
   - 工况注入：Vin 台阶、负载突变、目标电压变化、启停命令
   - 输出：`cmd_start/cmd_stop`, `target_v`, `target_i_lim`, `Vin`, `Rload`

## 5. 平均 Boost 建议方程（连续域）
第一版可用经典平均模型（CCM 为主，轻载用 DCM 修正只在控制器侧先近似处理）：

1. 电感方程：  
`diL/dt = (Vin - (1-D)*Vout - rL*iL) / L`

2. 输出电容方程：  
`dVout/dt = ((1-D)*iL - Vout/Rload - i_esr_load) / Cout`

3. ESR 近似：  
可用 `Vout_meas = Vcap + ESR_C * iC`，或先忽略 ESR 做 v1。

## 6. 模型 I/O 定义
输入（外部给模型）：
1. `Vin_cmd`（V）
2. `Rload_cmd`（ohm）或 `Iload_cmd`（A）
3. `target_v_cmd`（V）
4. `target_i_lim_cmd`（A）
5. `start_cmd` / `soft_stop_cmd` / `stop_cmd`

输出（用于对比固件行为）：
1. `Vout`, `Iin`, `Iout`, `iL`
2. `Duty_cmd`
3. `system_state`（`SYS_IDLE/STARTUP/RUN_CV/RUN_CC/STOPPING`）
4. `dcdc_error`（`DCDC_Error_t`）
5. `is_dcm`
6. `pfm_active`
7. 调试量：`i_ref_target`, `i_ref_ramped`, `duty_ff`, `duty_fb`

## 7. 初始参数表（可先跑）
1. 控制离散步长 `Ts_ctrl = 1e-4`（10kHz）
2. 电压环分频 `VOLT_LOOP_DIV = 20`
3. 电流环分频 `CURRENT_LOOP_DIV = 1`
4. 目标电压范围 `30~54V`（默认 48V）
5. DCDC内部输入限流范围 `1~14A`，当前 UI/Modbus 默认测试目标仍按 `5A`
6. 硬保护阈值：
   - `I_CRITICAL_LIMIT = 20A`
   - `V_IN_MIN_LIMIT = 12V`
   - `V_BUS_MAX_LIMIT = 62V`（54+8）
7. ADC 比例（来自当前驱动）：
   - `V_scale = 0.03164 V/count`
   - `I_scale = 0.008059 A/count`

## 7.1 已从 PCB/BOM 提取并写入模型的硬件参数
1. 功率板资料：`E:\NTP012_mini\schematic diagram\AL5\BOM_10868295A_Y11.xls`
2. 控制板资料：`E:\NTP012_mini\schematic diagram\PS5\BOM_10868295A_Y10.xls`
3. 主电感：`L1 = 15uH`，型号 `RSPQ2918-150M / PQ2918-15uH`
   - DCR typ `2.6mΩ`
   - DCR max `2.86mΩ`
   - Irms `28A`
   - Isat `21.9A`
4. 高压侧电容：暂按 `330uF*4 + 100uF*2 = 1520uF`
5. 低压侧电容：暂按 `470uF*2 = 940uF`
6. 电流采样放大器：`INA193AIDBVR`，采样输出 RC 为 `36R + 220nF`
7. 采样电阻：按现场确认的 `10mΩ` 并联等效 `5mΩ`
8. 功率 MOS：`SP010N07AGTH`
   - `Rds_on typ = 6.7mΩ @ Vgs=10V, Id=30A`
   - `Rds_on max = 8.5mΩ @ Vgs=10V, Id=30A`
   - 模型暂按工作温度单颗 `12mΩ`
   - Boost 电路只按 2 颗 MOS 并联，等效 `6mΩ`
   - 另外 2 颗 MOS 属于 Buck 电路，不参与当前 Boost 仿真
9. 主二极管/整流器件：`SL20100DS`
   - `Vf typ = 0.55V @ IF=10A, TJ=25℃`
   - `Vf typ = 0.65V @ IF=20A, TJ=25℃`
10. 330uF/63V 电解电容：单颗纹波电流 `1.65A@100kHz`，截图资料中 ESR 未给出
11. 电容组等效 ESR：资料未给明确值，模型先用占位值 `Cout ESR=35mΩ`、`Cin ESR=40mΩ`，后续建议实测校准

## 8. 你需要补充的硬件参数（越全越准）
1. 输出电容 `Cout`、输入电容 `Cin` 的实际 ESR
2. MOS 工作温度下的板上等效 `Rds_on`
3. 二极管在板上散热条件下的实际压降曲线
4. 采样链路零点偏置（输入电流、输出电流各自）
5. PWM 占空比到实际开关的死区/最小导通约束
6. 典型负载范围（空载、轻载、额定载）
7. 实测启动/停机时序（用于校准软启动斜率）

## 9. 第一版搭建步骤（可直接开工）
1. 在 Simulink 新建 `NTP012_DCDC_Avg_v1.slx`。
2. 顶层放四个子系统：`Plant_Boost_Avg / Meas_ADC_Emu / Ctrl_DCDC_Discrete / Scenario_Manager`。
3. `Ctrl_DCDC_Discrete` 用离散子系统，采样时间设 `1e-4`。
4. 电压环内部用计数器每 20 次更新一次；电流环每次更新。
5. 先只实现 3 个保护：输入欠压、输出过压、输入过流。
6. 启动逻辑先做：`IDLE -> STARTUP -> RUN_CV/RUN_CC -> STOPPING -> IDLE`。
7. 跑基础工况：`Vin=24V, target=54V`，看能否稳定到目标附近。
8. 再跑扰动工况：负载突变、Vin 下跌、目标阶跃，观察与 SWO 趋势是否一致。

## 10. 测试工况清单（v1）
1. `Vin=18V`，`target=54V`，轻载到重载阶跃
2. `Vin=24V`，`target=54V`，空载与轻载切换
3. 运行中 `target_v: 48 -> 54 -> 42V`
4. 运行中 `Vin: 24 -> 16V`（验证欠压保护路径）
5. 启动瞬间（软启动斜率与过冲）
6. 停机瞬间（soft stop 与 hard stop）

## 11. 与当前固件的一致性边界（避免误会）
1. 该模型第一版用于算法验证，不用于绝对效率/纹波精度。
2. `DCDC_TEST_Driver.h` 中部分声明在 `.c` 内未实现，仿真只跟随 `.c` 实际逻辑。
3. 当前源码中文注释存在编码历史问题，本方案仅按代码行为抽象，不改源码。

## 12. 2026-05-28 DCDC 更新同步点
1. PFM 阈值同步为：普通 PFM `+1.0V` 进入、`+0.5V` 退出；硬 PFM `+2.0V` 进入、`+0.8V` 退出。
2. 输出过压快速降流同步为：超过目标 `1.0V` 后按 `300A/s` 降低输入电流参考。
3. 输出欠压快速升流同步为：低于目标 `2.0V` 且输入电流有余量时按 `50A/s` 升高输入电流参考。
4. 启动阶段同步为：输入功率从 `24W` 起步，按 Vin 和输出追踪情况在 `20W/s`、`60W/s`、`40W/s回退` 之间调整，最大 `160W`。
5. 启动阶段硬 PFM 允许介入：如果输出跑在软目标前面并超过硬 PFM 阈值，模型同样把 duty 置零。
6. ADC3 定相采样和相位扫描属于底层采样诊断，本版 Simulink 只记录为待建模项，暂不放进控制数学模型。
