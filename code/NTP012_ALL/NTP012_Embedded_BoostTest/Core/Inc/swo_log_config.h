#ifndef SWO_LOG_CONFIG_H
#define SWO_LOG_CONFIG_H

/**
 * @file swo_log_config.h
 * @brief SWO 调试日志开关配置文件，用于集中控制现场打印范围。
 *
 * 本文件只定义日志开关和 SWO 基础参数，不直接访问硬件寄存器。
 * 调用关系：swo_log.h 会包含本文件；业务模块只包含 swo_log.h，
 * 现场调试时优先修改本文件中的一键开关，避免误改 SWO/ITM 底层实现。
 */

/* 全局日志开关：置 0 后所有 SWO 日志宏保留调用点但不输出。 */
#ifndef SWO_LOG_GLOBAL_ENABLE
#define SWO_LOG_GLOBAL_ENABLE 1U
#endif

/* 一键状态日志：打开启动、状态机等低频关键事件，便于联调时确认系统阶段。 */
#ifndef SWO_LOG_STATE_ENABLE
#define SWO_LOG_STATE_ENABLE 1U
#endif

/* 一键物理量日志：打开温度、压力、电压、电流等低频采样快照，便于和 UI/CSV 对齐。 */
#ifndef SWO_LOG_PHYSICAL_ENABLE
#define SWO_LOG_PHYSICAL_ENABLE 1U
#endif

/* 一键通信日志：打开 Modbus/485 诊断日志，同时 CAN 和命令入口仍由独立开关控制。 */
#ifndef SWO_LOG_COMM_ENABLE
#define SWO_LOG_COMM_ENABLE 1U
#endif

/* 一键保护对比日志：打开新旧保护链低频对比，便于确认影子保护没有跑偏。 */
#ifndef SWO_LOG_PROTECT_TRACE_ENABLE
#define SWO_LOG_PROTECT_TRACE_ENABLE 1U
#endif

/* PB3/SWO 引脚配置开关：已有外部初始化时可置 0，避免重复改 GPIO 模式。 */
#ifndef SWO_LOG_CONFIGURE_PB3
#define SWO_LOG_CONFIGURE_PB3 1U
#endif

/* SWO 输出波特率：需与 STM32CubeProgrammer/SWV Viewer 侧配置一致。 */
#ifndef SWO_LOG_BAUD_HZ
#define SWO_LOG_BAUD_HZ 2000000U
#endif

/* 单字符等待重试次数：限制 SWV 未连接时的等待时间，避免阻塞控制循环。 */
#ifndef SWO_LOG_CHAR_RETRY_COUNT
#define SWO_LOG_CHAR_RETRY_COUNT 64U
#endif

/* 系统心跳日志间隔：用于确认主循环仍在运行，不能设置过小。 */
#ifndef SWO_LOG_HEARTBEAT_INTERVAL_MS
#define SWO_LOG_HEARTBEAT_INTERVAL_MS 1000U
#endif

/* 启动日志跟随状态日志总开关，便于一次打开/关闭开机阶段输出。 */
#ifndef SWO_LOG_BOOT_ENABLE
#define SWO_LOG_BOOT_ENABLE SWO_LOG_STATE_ENABLE
#endif

/* 状态机日志跟随状态日志总开关，用于观察系统阶段切换。 */
#ifndef SWO_LOG_SYS_CTRL_ENABLE
#define SWO_LOG_SYS_CTRL_ENABLE SWO_LOG_STATE_ENABLE
#endif

/* 保护动作日志：打开保护触发来源和 DCDC 故障关机入口，便于现场定位停机原因。 */
#ifndef SWO_LOG_PROTECT_ENABLE
#define SWO_LOG_PROTECT_ENABLE 1U
#endif

/* 新旧保护对比日志跟随保护对比总开关，用于当前保护拆分验证。 */
#ifndef SWO_LOG_PROTECT_COMPARE_ENABLE
#define SWO_LOG_PROTECT_COMPARE_ENABLE SWO_LOG_PROTECT_TRACE_ENABLE
#endif

/* DCDC 状态日志跟随状态日志总开关，不改变 DCDC 控制逻辑。 */
#ifndef SWO_LOG_DCDC_ENABLE
#define SWO_LOG_DCDC_ENABLE 0U
#endif

/* DCDC 快照日志一键开关：置 1 时由 100ms 任务低频打印 DCDC 关键闭环变量，禁止放到 10kHz 中断内直接打印。 */
#ifndef SWO_LOG_DCDC_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_SNAPSHOT_ENABLE 0U
#endif

/* DCDC 基础快照开关：测试时打开，仅输出低频基础量，避免打开详细/ADC相位日志造成刷屏。 */
#ifndef SWO_LOG_DCDC_BASIC_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_BASIC_SNAPSHOT_ENABLE 0U
#endif

/* DCDC 详细快照开关：默认关闭，只在专项排查目标链路、DCM/PFM、PID细节时打开，避免SWO丢字粘连。 */
#ifndef SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE 0U
#endif

/* DCDC 电压环积分诊断开关：默认打开，仅500ms输出一条低频快照，用于确认积分是否在CC/CV切换时堆高。 */
#ifndef SWO_LOG_DCDC_PID_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_PID_SNAPSHOT_ENABLE 0U
#endif

/* DCDC ADC2 注入采样对比日志开关：ADC3 定相验证期间默认关闭，避免混淆两条诊断链路。 */
#ifndef SWO_LOG_DCDC_ADC_INJECTED_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_ADC_INJECTED_SNAPSHOT_ENABLE 0U
#endif

/* DCDC ADC3 PWM 定相采样对比日志开关：输出 adc2Win10/adc3Win10/adcCmp10，用于直接评估ADC3 8点平均降噪效果。 */
#ifndef SWO_LOG_DCDC_ADC3_PWM_SYNC_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_ADC3_PWM_SYNC_SNAPSHOT_ENABLE 0U
#endif

/* DCDC ADC3 相位扫描开关：基础 DCDC 日志打开时仍保持关闭，避免测试时自动切换TIM3_CH4采样相位。 */
#ifndef SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE
#define SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE 0U
#endif

/* Modbus/485 日志跟随通信日志总开关，默认关闭。 */
#ifndef SWO_LOG_MODBUS_ENABLE
#define SWO_LOG_MODBUS_ENABLE SWO_LOG_COMM_ENABLE
#endif

/* CAN 最小自检日志：默认低频打开，用于 CANoe 收发链路验证；如现场日志过多可置 0。 */
#ifndef SWO_LOG_CAN_ENABLE
#define SWO_LOG_CAN_ENABLE 1U
#endif

/* 统一控制命令日志：跟随通信日志总开关，用于观察 Modbus/CAN 是否成功提交统一命令。 */
#ifndef SWO_LOG_COMMAND_ENABLE
#define SWO_LOG_COMMAND_ENABLE 1U
#endif

/* ADC 原始日志默认关闭，避免采样周期内大量打印影响控制节拍。 */
#ifndef SWO_LOG_ADC_ENABLE
#define SWO_LOG_ADC_ENABLE 0U
#endif

/* 温度专项日志默认关闭；物理量统一走传感器快照日志。 */
#ifndef SWO_LOG_TEMP_ENABLE
#define SWO_LOG_TEMP_ENABLE 0U
#endif

/* 传感器快照日志跟随物理量总开关，用于查看温度、压力、电压等字段。 */
#ifndef SWO_LOG_SENSOR_ENABLE
#define SWO_LOG_SENSOR_ENABLE SWO_LOG_PHYSICAL_ENABLE
#endif

#endif /* SWO_LOG_CONFIG_H */
