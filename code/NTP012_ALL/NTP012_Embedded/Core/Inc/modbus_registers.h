#ifndef MODBUS_REGISTERS_H
#define MODBUS_REGISTERS_H

/**
 * @file modbus_registers.h
 * @brief 声明 Modbus 寄存器表、版本选择、读写校验和 UI 快照映射接口。
 *
 * 本文件只描述寄存器地址、寄存器缓存和寄存器访问接口，不处理 RTU 帧、
 * CRC、RS485 方向脚或串口 DMA。ModbusRTU_handle.c 收到完整请求后调用
 * 本文件声明的接口完成寄存器读写，后续如需兼容 v4/v5，优先在本文件中
 * 通过 MODBUS_PROTOCOL_VERSION 选择寄存器表。
 */

#include <stdint.h>

#include "control_diagnostic.h"
#include "control_state_machine.h"
#include "param_data.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Modbus v4 协议版本号：预留给旧上位机兼容，不在当前阶段主动实现。 */
#define MODBUS_PROTOCOL_VERSION_V4 4U

/* Modbus v5 协议版本号：当前 NTP012 mini UI 使用的寄存器协议。 */
#define MODBUS_PROTOCOL_VERSION_V5 5U

/* 当前编译使用的 Modbus 协议版本：默认使用 v5，后续可由工程宏覆盖。 */
#ifndef MODBUS_PROTOCOL_VERSION
#define MODBUS_PROTOCOL_VERSION MODBUS_PROTOCOL_VERSION_V5
#endif

/* UI 诊断寄存器版本：上位机用该值判断当前快照字段布局。 */
#define MODBUS_DIAG_REGISTER_VERSION MODBUS_PROTOCOL_VERSION

/* 保持寄存器地址：系统控制命令寄存器。 */
#define REG_SYS_CONTROL 0x0000U

/* 保持寄存器地址：DCDC 目标输出电压，单位 0.1V。 */
#define REG_SYS_TARGET_OUTPUT_VOLTAGE_10X 0x0001U

/* 保持寄存器地址：DCDC 输入电流目标，单位 0.1A。 */
#define REG_SYS_INPUT_CURRENT_10X 0x0002U

/* 调试保持寄存器地址：进氢阀命令输出。 */
#define REG_INLET_VALVE_CONTRL 0x0003U

/* 调试保持寄存器地址：排气阀命令输出。 */
#define REG_EXHAUST_VALVE_CONTRL 0x0004U

/* 调试保持寄存器地址：风扇占空比命令输出。 */
#define REG_FAN_CONTRL 0x0005U

/* 调试保持寄存器地址：DCDC 手动控制命令。 */
#define REG_DCDC_CONTRL 0x0006U

/* 控制保持寄存器末地址：用于判断 0x03/0x10 是否越界访问控制区。 */
#define REG_HOLDING_CONTROL_END REG_DCDC_CONTRL

/* UI 注入开关寄存器：0 使用实时数据，非 0 使用注入缓存。 */
#define REG_UI_INJECT_ENABLE 0x0100U

/* UI 注入起始寄存器：镜像输入寄存器 0x0001。 */
#define REG_UI_INJECT_START 0x0101U

/* UI 注入结束寄存器：镜像输入寄存器 0x002F。 */
#define REG_UI_INJECT_END 0x012FU

/* UI 注入缓存数量：覆盖输入寄存器 0x0001~0x002F。 */
#define REG_UI_INJECT_REGISTER_COUNT ((uint16_t)(REG_UI_INJECT_END - REG_UI_INJECT_START + 1U))

/* 单帧最多写入保持寄存器数量：包含 UI 注入开关和注入镜像区。 */
#define MODBUS_MAX_WRITE_HOLDING_REGS (REG_UI_INJECT_REGISTER_COUNT + 1U)

/* 在线参数保持寄存器起始地址：普通参数按 ParamId 顺序排列。 */
#define REG_PARAM_START 0x0200U

/* 在线参数保持寄存器结束地址：0x0200 + PARAM_ID_COUNT - 1。 */
#define REG_PARAM_END ((uint16_t)(REG_PARAM_START + (uint16_t)PARAM_ID_COUNT - 1U))

/* 排气 5 档参数保持寄存器起始地址：每档 3 个寄存器，必须整表写入。 */
#define REG_PARAM_PURGE_START 0x0220U

/* 每个排气电流档位的寄存器数量：电流上限、排气周期、单次打开时间。 */
#define REG_PARAM_PURGE_REGS_PER_BAND 3U

/* 排气整表寄存器数量：5 档 * 每档 3 个寄存器。 */
#define REG_PARAM_PURGE_REGISTER_COUNT \
    ((uint16_t)(HYDROGEN_CONTROL_PURGE_PARAM_COUNT * REG_PARAM_PURGE_REGS_PER_BAND))

/* 排气 5 档参数保持寄存器结束地址。 */
#define REG_PARAM_PURGE_END ((uint16_t)(REG_PARAM_PURGE_START + REG_PARAM_PURGE_REGISTER_COUNT - 1U))

/* UI 输入寄存器地址：寄存器协议版本。 */
#define REG_UI_PAYLOAD_VERSION 0x0000U

/* UI 输入寄存器地址：当前系统状态。 */
#define REG_UI_CURRENT_STATUS 0x0001U

/* UI 输入寄存器地址：上一次系统状态。 */
#define REG_UI_LAST_STATUS 0x0002U

/* UI 输入寄存器地址：当前事件严重度。 */
#define REG_UI_SEVERITY 0x0003U

/* UI 输入寄存器地址：DCDC 输出电压，单位 0.1V。 */
#define REG_UI_SYSTEM_VOLTAGE_10X 0x0004U

/* UI 输入寄存器地址：DCDC 输出电流，单位 0.1A。 */
#define REG_UI_SYSTEM_CURRENT_10X 0x0005U

/* UI 输入寄存器地址：电堆电压，单位 0.1V。 */
#define REG_UI_STACK_VOLTAGE_10X 0x0006U

/* UI 输入寄存器地址：电堆电流，单位 0.1A。 */
#define REG_UI_STACK_CURRENT_10X 0x0007U

/* UI 输入寄存器地址：电堆温度，按 int16_t 解释，单位摄氏度。 */
#define REG_UI_STACK_TEMP_C 0x0008U

/* UI 输入寄存器地址：进氢压力，单位 kPa。 */
#define REG_UI_IN_H2_PRESSURE_KPA 0x0009U

/* UI 输入寄存器地址：风扇占空比，单位百分比。 */
#define REG_UI_FAN_DUTY_PCT 0x000AU

/* UI 输入寄存器地址：阀命令 bitmask，bit0 进氢阀，bit1 排气阀。 */
#define REG_UI_VALVE_STATUS_BITS 0x000BU

/* UI 输入寄存器地址：最后新出现的单故障兼容码；当前故障列表请用 active_fault_bits。 */
#define REG_UI_CURRENT_FAULT_CODE 0x000CU

/* UI 输入寄存器地址：最近一次非零历史故障码，故障恢复后仍保留追溯值。 */
#define REG_UI_LAST_FAULT_CODE 0x000DU

/* UI 输入寄存器地址：DCDC 内部原始故障码。 */
#define REG_UI_DCDC_FAULT_CODE 0x000EU

/* UI 输入寄存器地址：当前保护来源。 */
#define REG_UI_PROTECT_SOURCE 0x000FU

/* UI 输入寄存器地址：保护从无到有的触发次数。 */
#define REG_UI_PROTECTION_TRIGGER_COUNT 0x0010U

/* UI 输入寄存器地址：传感器自检 bitmask。 */
#define REG_UI_SENSOR_SELF_CHECK_BITS 0x0011U

/* UI 输入寄存器地址：启动条件 bitmask。 */
#define REG_UI_START_CONDITION_BITS 0x0012U

/* UI 输入寄存器地址：启动阻塞原因。 */
#define REG_UI_START_BLOCK_REASON 0x0013U

/* UI 输入寄存器地址：复位或关机原因。 */
#define REG_UI_RESET_REASON 0x0014U

/* UI 输入寄存器地址：当前状态机镜像状态。 */
#define REG_UI_STATE_MACHINE_STATE 0x0015U

/* UI 输入寄存器地址：上一次状态机镜像状态。 */
#define REG_UI_STATE_MACHINE_LAST 0x0016U

/* UI 输入寄存器地址：DCDC 允许输出镜像。 */
#define REG_UI_DCDC_ENABLE 0x0017U

/* UI 输入寄存器地址：DCDC 目标电压镜像，单位 0.1V。 */
#define REG_UI_DCDC_TARGET_VOLTAGE_10X 0x0018U

/* UI 输入寄存器地址：DCDC 输入电流目标镜像，单位 0.1A。 */
#define REG_UI_DCDC_TARGET_CURRENT_10X 0x0019U

/* UI 输入寄存器地址：最近事件 tick 高 16 位，单位 ms。 */
#define REG_UI_EVENT_TICK_HIGH 0x001AU

/* UI 输入寄存器地址：最近事件 tick 低 16 位，单位 ms。 */
#define REG_UI_EVENT_TICK_LOW 0x001BU

/* UI 输入寄存器地址：事件快照电堆电压，单位 0.1V。 */
#define REG_UI_SNAPSHOT_PILE_VOLTAGE_10X 0x001CU

/* UI 输入寄存器地址：事件快照电堆电流，单位 0.1A。 */
#define REG_UI_SNAPSHOT_PILE_CURRENT_10X 0x001DU

/* UI 输入寄存器地址：事件快照 DCDC 输出电压，单位 0.1V。 */
#define REG_UI_SNAPSHOT_DC_VOLTAGE_10X 0x001EU

/* UI 输入寄存器地址：事件快照 DCDC 输出电流，单位 0.1A。 */
#define REG_UI_SNAPSHOT_DC_CURRENT_10X 0x001FU

/* UI 输入寄存器地址：事件快照电堆温度，按 int16_t 解释。 */
#define REG_UI_SNAPSHOT_PILE_TEMP_C 0x0020U

/* UI 输入寄存器地址：事件快照 DCDC 温度，按 int16_t 解释。 */
#define REG_UI_SNAPSHOT_DC_TEMP_C 0x0021U

/* UI 输入寄存器地址：事件快照环境温度，按 int16_t 解释。 */
#define REG_UI_SNAPSHOT_ENV_TEMP_C 0x0022U

/* UI 输入寄存器地址：事件快照进氢压力，单位 0.1kPa。 */
#define REG_UI_SNAPSHOT_IN_H2_PRESSURE_10X 0x0023U

/* UI 输入寄存器地址：旧氢瓶压力快照保留地址，当前硬件无瓶压闭环，固定返回 0。 */
#define REG_UI_SNAPSHOT_BOTTLE_H2_PRESSURE_10X 0x0024U

/* UI 输入寄存器地址：设备 ID 高 16 位。 */
#define REG_UI_DEVICE_ID_HIGH 0x0025U

/* UI 输入寄存器地址：设备 ID 低 16 位。 */
#define REG_UI_DEVICE_ID_LOW 0x0026U

/* UI 输入寄存器地址：硬件版本。 */
#define REG_UI_HARDWARE_VERSION 0x0027U

/* UI 输入寄存器地址：软件版本数字 0~3。 */
#define REG_UI_SOFTWARE_VERSION_HIGH 0x0028U

/* UI 输入寄存器地址：软件版本数字 4~7。 */
#define REG_UI_SOFTWARE_VERSION_LOW 0x0029U

/* UI 输入寄存器地址：当前所有故障 bit0~bit15。 */
#define REG_UI_ACTIVE_FAULT_BITS_LOW 0x002AU

/* UI 输入寄存器地址：当前所有故障 bit16~bit31，当前预留。 */
#define REG_UI_ACTIVE_FAULT_BITS_HIGH 0x002BU

/* UI 输入寄存器地址：排氢阀开启次数低 16 位，关闭到打开算一次。 */
#define REG_UI_PURGE_OPEN_COUNT_LOW 0x002CU

/* UI 输入寄存器地址：排氢阀开启次数高 16 位，和低 16 位组成 uint32_t。 */
#define REG_UI_PURGE_OPEN_COUNT_HIGH 0x002DU

/* UI 输入寄存器地址：排氢阀累计开启时间低 16 位，单位 ms。 */
#define REG_UI_PURGE_OPEN_TIME_MS_LOW 0x002EU

/* UI 输入寄存器地址：排氢阀累计开启时间高 16 位，和低 16 位组成 uint32_t ms。 */
#define REG_UI_PURGE_OPEN_TIME_MS_HIGH 0x002FU

/* 输入寄存器数量：合法输入寄存器范围为 0x0000~0x002F。 */
#define MODBUS_INPUT_REGISTER_COUNT 0x0030U

/* 输入寄存器单帧最大读取数量：用于保证响应不超过本地发送缓冲区。 */
#define MODBUS_MAX_READ_INPUT_REGS MODBUS_INPUT_REGISTER_COUNT

/* 系统控制命令：上位机通过 0x10 写 REG_SYS_CONTROL。 */
typedef enum
{
    CMD_SHUTDOWN = 0x55U,       /* 关机命令：要求旧状态机进入关机流程。 */
    CMD_POWERON = 0xAAU,        /* 开机命令：要求旧状态机进入启动流程。 */
    CMD_EMERGENCY_STOP = 0xCCU, /* 急停命令：要求系统进入保护停机状态。 */
    CMD_RESET = 0x66U           /* 复位命令：清理 UI 故障显示并重新进入启动入口。 */
} SystemCommand;

/* 简化系统状态：仅供 Modbus 保持寄存器和旧 UI 缓存使用。 */
typedef enum
{
    STATUS_INIT = 0U,    /* 初始化状态。 */
    STATUS_STANDBY = 1U, /* 待机状态。 */
    STATUS_RUNNING = 2U, /* 运行状态。 */
    STATUS_FAULT = 3U    /* 故障状态。 */
} SystemStatus;

/* 简化故障等级：仅供 Modbus 旧缓存使用，真实故障以统一故障字段为准。 */
typedef enum
{
    FAULT_NONE = 0U,    /* 无故障。 */
    FAULT_WARNING = 1U, /* 报警级别。 */
    FAULT_ERROR = 2U    /* 故障级别。 */
} FaultLevel;

/* Modbus 映射缓存：周期刷新后供寄存器读取使用。 */
typedef struct
{
    uint16_t system_control;              /* 系统控制命令缓存。 */
    uint16_t target_output_voltage_10x;   /* 目标输出电压，单位 0.1V。 */
    uint16_t input_current_10x;           /* 输入电流目标，单位 0.1A。 */
    uint16_t inlet_valve_in;              /* 进氢阀调试命令缓存。 */
    uint16_t exhaust_valve_in;            /* 排气阀调试命令缓存。 */
    uint16_t fan_ctrl;                    /* 风扇调试命令缓存。 */
    uint16_t dcdc_ctrl;                   /* DCDC 调试命令缓存。 */
    uint16_t system_status;               /* UI 简化系统状态缓存。 */
    uint16_t fault_level;                 /* UI 简化故障等级缓存。 */
    uint16_t output_power;                /* 输出功率旧字段，保留兼容。 */
    uint16_t system_voltage;              /* DCDC 输出电压，单位 0.1V。 */
    uint16_t system_current;              /* DCDC 输出电流，单位 0.1A。 */
    uint16_t stack_voltage;               /* 电堆电压，单位 0.1V。 */
    uint16_t stack_current;               /* 电堆电流，单位 0.1A。 */
    int16_t stack_temp;                   /* 电堆温度，单位摄氏度。 */
    uint16_t hydrogen_pressure;           /* 进氢压力，单位 kPa。 */
    uint16_t fan_opening;                 /* 风扇占空比，单位百分比。 */
    uint16_t inlet_valve;                 /* 进氢阀旧显示缓存，阀无反馈。 */
    uint16_t exhaust_valve;               /* 排气阀旧显示缓存，阀无反馈。 */
    uint16_t fault_code1;                 /* 当前代表故障码缓存。 */
    uint16_t fault_code2;                 /* DCDC 原始故障码缓存。 */
} SystemData;

/* Modbus 寄存器实时缓存：由 ModbusRegisters_Init() 和 update_system_data() 维护。 */
extern SystemData sys_data;

/* DCDC 调试控制标志：写 REG_DCDC_CONTRL 时置位，保留旧调试入口兼容。 */
extern uint8_t DCDC_Test_Contrl_Flag;

/* 初始化 Modbus 寄存器缓存和 UI 注入缓存；由 ModbusRTU_Simple_Init() 调用。 */
void ModbusRegisters_Init(void);

/* 判断保持寄存器读写是否完全落在控制寄存器范围内。 */
uint8_t ModbusRegisters_IsControlHoldingRange(uint16_t startAddr, uint16_t regCount);

/* 判断保持寄存器读写是否完全落在 UI 注入寄存器范围内。 */
uint8_t ModbusRegisters_IsUiInjectHoldingRange(uint16_t startAddr, uint16_t regCount);

/* 判断保持寄存器读写是否完全落在在线参数寄存器范围内。 */
uint8_t ModbusRegisters_IsParamHoldingRange(uint16_t startAddr, uint16_t regCount);

/* 读取单个保持寄存器缓存值，未知地址返回 0。 */
uint16_t ModbusRegisters_GetHoldingValue(uint16_t regAddr);

/* 校验单个保持寄存器写入值是否合法，合法返回 1，非法返回 0。 */
uint8_t ModbusRegisters_ValidateHoldingValue(uint16_t regAddr, uint16_t regValue);

/* 校验 0x10 整帧保持寄存器写入值是否合法，合法返回 1，非法返回 0。 */
uint8_t ModbusRegisters_ValidateHoldingFrame(uint16_t startAddr, uint16_t regCount, const uint16_t *regValues);

/* 判断本次写入是否需要先同步 UI 注入缓存，避免启用注入后未写字段跳 0。 */
uint8_t ModbusRegisters_ShouldSyncUiInject(uint16_t regAddr, uint16_t regValue);

/* 写入单个保持寄存器，并执行对应的控制副作用。 */
void ModbusRegisters_SetHoldingValue(uint16_t regAddr, uint16_t regValue);

/* 写入一帧保持寄存器，并处理需要整帧提交的参数。 */
void ModbusRegisters_SetHoldingFrame(uint16_t startAddr, uint16_t regCount, const uint16_t *regValues);

/* 0x10 整帧写入完成后，如目标电压/输入限流发生变化，则统一提交 DCDC 目标。 */
void ModbusRegisters_CommitDcdcTargetsIfTouched(uint16_t startAddr, uint16_t regCount);

/* 同步 UI 注入缓存为当前实时值，通常在注入开关从 0 写 1 前调用。 */
void ModbusRegisters_SyncUiInject(void);

/* 读取单个 UI 输入寄存器，注入打开时优先返回注入缓存。 */
uint16_t ModbusRegisters_GetUiValue(uint16_t regAddr,
                                    const DiagnosticInfo *diagnosticInfo,
                                    const StateMachineOutput *stateOutput);

/* 周期刷新 Modbus 实时测量缓存；保留旧接口名供 main 和 DCDC 调用。 */
void update_system_data(void);

#ifdef __cplusplus
}
#endif

#endif /* MODBUS_REGISTERS_H */
