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

/* 一键状态日志：控制启动、状态机、DCDC 状态类低频关键事件。 */
#ifndef SWO_LOG_STATE_ENABLE
#define SWO_LOG_STATE_ENABLE 1U
#endif

/* 一键物理量日志：控制温度、压力、电压、电流等采样快照类日志。 */
#ifndef SWO_LOG_PHYSICAL_ENABLE
#define SWO_LOG_PHYSICAL_ENABLE 1U
#endif

/* 一键通信日志：控制 Modbus/485 收发诊断日志，默认关闭以免刷屏。 */
#ifndef SWO_LOG_COMM_ENABLE
#define SWO_LOG_COMM_ENABLE 0U
#endif

/* 一键保护对比日志：用于验证新旧保护链差异，默认保留低频对比输出。 */
#ifndef SWO_LOG_PROTECT_TRACE_ENABLE
#define SWO_LOG_PROTECT_TRACE_ENABLE 0U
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

/* 保护动作日志默认关闭，避免保护循环中高频重复输出。 */
#ifndef SWO_LOG_PROTECT_ENABLE
#define SWO_LOG_PROTECT_ENABLE 0U
#endif

/* 新旧保护对比日志跟随保护对比总开关，用于当前保护拆分验证。 */
#ifndef SWO_LOG_PROTECT_COMPARE_ENABLE
#define SWO_LOG_PROTECT_COMPARE_ENABLE SWO_LOG_PROTECT_TRACE_ENABLE
#endif

/* DCDC 状态日志跟随状态日志总开关，不改变 DCDC 控制逻辑。 */
#ifndef SWO_LOG_DCDC_ENABLE
#define SWO_LOG_DCDC_ENABLE SWO_LOG_STATE_ENABLE
#endif

/* DCDC 快照日志一键开关：置 1 时由 100ms 任务低频打印 DCDC 关键闭环变量，禁止放到 10kHz 中断内直接打印。 */
#ifndef SWO_LOG_DCDC_SNAPSHOT_ENABLE
#define SWO_LOG_DCDC_SNAPSHOT_ENABLE 1U
#endif

/* Modbus/485 日志跟随通信日志总开关，默认关闭。 */
#ifndef SWO_LOG_MODBUS_ENABLE
#define SWO_LOG_MODBUS_ENABLE SWO_LOG_COMM_ENABLE
#endif

/* ADC 原始日志默认关闭，避免采样周期内大量打印。 */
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
