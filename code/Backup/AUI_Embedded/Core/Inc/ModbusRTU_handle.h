#ifndef __MODBUSRTU_HANDLE_H__
#define __MODBUSRTU_HANDLE_H__

#include <string.h>

#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_ctrl.h"
#include "tim.h"
#include "usart.h"
#include "flash_helper.h"

/* 寄存器地址定义 */
#define REG_SYS_CONTROL          0x0000  // 系统控制命令
#define REG_SYS_REQUEST_POWER    0x0001  // 系统请求功率
/* 寄存器地址定义 (测试用)*/
#define REG_INLET_VALVE_CONTRL   0x0002  // 进氢阀控制
#define REG_EXHAUST_VALVE_CONTRL 0x0003  // 排氢阀控制
#define REG_FAN_CONTRL			 0x0004  // 风扇控制
#define REG_DCDC_CONTRL			 0x0005  // DCDC控制

#define REG_SYS_STATUS           0x0000  // 系统运行状态
#define REG_FAULT_LEVEL          0x0001  // 故障等级
#define REG_OUTPUT_POWER         0x0002  // 系统输出功率
#define REG_SYS_VOLTAGE          0x0003  // 系统电压
#define REG_SYS_CURRENT          0x0004  // 系统电流
#define REG_STACK_VOLTAGE        0x0005  // 电堆电压
#define REG_STACK_CURRENT        0x0006  // 电堆电流
#define REG_STACK_TEMP           0x0007  // 电堆温度
#define REG_HYDROGEN_PRESSURE    0x0008  // 供氢压力
#define REG_FAN_OPENING          0x0009  // 风扇开度
#define REG_BLOWER_OPENING       0x000A  // 鼓风机开度
#define REG_INLET_VALVE_STAT     0x000B  // 进气阀状态
#define REG_EXHAUST_VALVE_STAT   0x000C  // 排气阀状态
#define REG_FAULT_CODE1          0x000D  // 故障码1-1
#define REG_FAULT_CODE2          0x000E  // 故障码1-2

/* 缓冲区大小 */
#define MODBUS_RX_BUFFER_SIZE    256
#define MODBUS_TX_BUFFER_SIZE    256
#define MODBUS_MIN_FRAME_LEN     4       // 最小帧长：地址+功能码+CRC(2)
#define MODBUS_MAX_FRAME_LEN     256


/* 系统控制命令定义 */
typedef enum {
    CMD_SHUTDOWN = 0x55,        // 关机
    CMD_POWERON = 0xAA,         // 开机
    CMD_EMERGENCY_STOP = 0xCC,  // 急停
    CMD_RESET = 0x66            // 复位
} SystemCommand;

/* 系统状态定义 */
typedef enum {
    STATUS_INIT = 0,            // 初始化
    STATUS_STANDBY = 1,         // 待机
    STATUS_RUNNING = 2,         // 运行
    STATUS_FAULT = 3            // 故障
} SystemStatus;

/* 故障等级定义 */
typedef enum {
    FAULT_NONE = 0,             // 无故障
    FAULT_WARNING = 1,          // 告警
    FAULT_ERROR = 2             // 故障
} FaultLevel;

/* Modbus帧结构 */
typedef struct {
    uint8_t buffer[MODBUS_RX_BUFFER_SIZE];
    uint16_t length;
    uint8_t slave_address;
    uint8_t function_code;
} ModbusFrame;

/* 系统数据存储结构 */
typedef struct {
    /* 保持寄存器（可读写） */
    uint16_t system_control;    // 系统控制命令
    uint16_t request_power;     // 系统请求功率 (0-3000W)
	
	/* 保持寄存器（可写） */
	uint16_t inlet_valve_in;
	uint16_t exhaust_valve_in;
	uint16_t fan_ctrl;
	uint16_t dcdc_ctrl;
	
    
    /* 输入寄存器（只读） */
    uint16_t system_status;     // 系统运行状态
    uint16_t fault_level;       // 故障等级
    uint16_t output_power;      // 系统输出功率 (0-3500W)
    uint16_t system_voltage;    // 系统电压 (0.0-999.9V, 实际值*10)
    uint16_t system_current;    // 系统电流 (0.0-999.9A, 实际值*10)
    uint16_t stack_voltage;     // 电堆电压 (0.0-999.9V, 实际值*10)
    uint16_t stack_current;     // 电堆电流 (0.0-999.9A, 实际值*10)
    int16_t stack_temp;         // 电堆温度 (-40~100℃)
    uint16_t hydrogen_pressure; // 供氢压力 (0-100kPa)
    uint16_t fan_opening;       // 风扇开度 (0-100%)
    uint16_t blower_opening;    // 鼓风机开度 (0-100%)
    uint16_t inlet_valve;       // 进气阀状态 (0:关 1:开)
    uint16_t exhaust_valve;     // 排气阀状态 (0:关 1:开)
    uint16_t fault_code1;       // 故障码1-1
    uint16_t fault_code2;       // 故障码1-2
} SystemData;

extern volatile uint8_t modbus_frame_ready;
extern SystemData sys_data;
extern uint8_t modbus_slave_address;

/* 函数声明 */
void ModbusRTU_Simple_Init(uint8_t slave_address);
void SerialProtocol_Simple_ProcessByte(uint8_t byte);
void HyBMS_Simple_Callback(void);
void Modbus_Reset_Rx_Buffer(void);
void update_system_data(void);

#endif
