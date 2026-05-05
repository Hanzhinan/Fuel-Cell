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

/* Holding register addresses */
#define REG_SYS_CONTROL          0x0000  // System command
#define REG_SYS_REQUEST_POWER    0x0001  // Requested power

/* Extra control registers for debug or service access */
#define REG_INLET_VALVE_CONTRL   0x0002  // Inlet valve control
#define REG_EXHAUST_VALVE_CONTRL 0x0003  // Exhaust valve control
#define REG_FAN_CONTRL           0x0004  // Fan control
#define REG_DCDC_CONTRL          0x0005  // DCDC control
#define REG_HOLDING_CONTROL_END  REG_DCDC_CONTRL

/* Writable UI injection registers for frontend real-link debug */
#define REG_UI_INJECT_ENABLE      0x0100U  // 0: live data, non-zero: use injected UI data
#define REG_UI_INJECT_START       0x0101U  // Mirrors input register 0x0001
#define REG_UI_INJECT_END         0x0129U  // Mirrors input register 0x0029
#define REG_UI_INJECT_REGISTER_COUNT ((uint16_t)(REG_UI_INJECT_END - REG_UI_INJECT_START + 1U))
#define MODBUS_MAX_WRITE_HOLDING_REGS (REG_UI_INJECT_REGISTER_COUNT + 1U)

/* Compact UI input registers for the new page */
#define REG_UI_PAYLOAD_VERSION                0x0000U  // Register schema version
#define REG_UI_CURRENT_STATUS                 0x0001U  // Current SYSTEM_* status
#define REG_UI_LAST_STATUS                    0x0002U  // Previous SYSTEM_* status
#define REG_UI_SEVERITY                       0x0003U  // Fault severity: 0 none, 1 warning, 2 error
#define REG_UI_SYSTEM_VOLTAGE_10X            0x0004U  // Current DCDC output voltage in 0.1V
#define REG_UI_SYSTEM_CURRENT_10X            0x0005U  // Current DCDC output current in 0.1A
#define REG_UI_STACK_VOLTAGE_10X             0x0006U  // Current stack voltage in 0.1V
#define REG_UI_STACK_CURRENT_10X             0x0007U  // Current stack current in 0.1A
#define REG_UI_STACK_TEMP_C                  0x0008U  // Current stack temperature, int16, unit C
#define REG_UI_IN_H2_PRESSURE_KPA            0x0009U  // Current inlet H2 pressure in kPa
#define REG_UI_FAN_DUTY_PCT                  0x000AU  // Current fan duty in percent
#define REG_UI_VALVE_STATUS_BITS             0x000BU  // Valve bitmask: bit0 inlet, bit1 exhaust
#define REG_UI_CURRENT_FAULT_CODE            0x000CU  // Current active fault code
#define REG_UI_LAST_FAULT_CODE               0x000DU  // Last recorded fault code
#define REG_UI_DCDC_FAULT_CODE               0x000EU  // Current DCDC fault code
#define REG_UI_PROTECT_SOURCE                0x000FU  // Last protection source ID
#define REG_UI_PROTECTION_TRIGGER_COUNT      0x0010U  // Total protection trigger count after power-on
#define REG_UI_SENSOR_SELF_CHECK_BITS        0x0011U  // Sensor self-check bitmask
#define REG_UI_START_CONDITION_BITS          0x0012U  // Start condition bitmask
#define REG_UI_START_BLOCK_REASON            0x0013U  // Start block reason enum
#define REG_UI_RESET_REASON                  0x0014U  // Reset reason enum
#define REG_UI_STATE_MACHINE_STATE           0x0015U  // Current state machine state
#define REG_UI_STATE_MACHINE_LAST            0x0016U  // Previous state machine state
#define REG_UI_DCDC_ENABLE                   0x0017U  // DCDC enable mirror
#define REG_UI_DCDC_TARGET_VOLTAGE_10X       0x0018U  // DCDC target voltage in 0.1V
#define REG_UI_DCDC_TARGET_CURRENT_10X       0x0019U  // DCDC target current in 0.1A
#define REG_UI_EVENT_TICK_HIGH               0x001AU  // High 16 bits of last event tick in ms
#define REG_UI_EVENT_TICK_LOW                0x001BU  // Low 16 bits of last event tick in ms
#define REG_UI_SNAPSHOT_PILE_VOLTAGE_10X     0x001CU  // Event snapshot stack voltage in 0.1V
#define REG_UI_SNAPSHOT_PILE_CURRENT_10X     0x001DU  // Event snapshot stack current in 0.1A
#define REG_UI_SNAPSHOT_DC_VOLTAGE_10X       0x001EU  // Event snapshot DCDC voltage in 0.1V
#define REG_UI_SNAPSHOT_DC_CURRENT_10X       0x001FU  // Event snapshot DCDC current in 0.1A
#define REG_UI_SNAPSHOT_PILE_TEMP_C          0x0020U  // Event snapshot stack temperature, int16, unit C
#define REG_UI_SNAPSHOT_DC_TEMP_C            0x0021U  // Event snapshot DCDC temperature, int16, unit C
#define REG_UI_SNAPSHOT_ENV_TEMP_C           0x0022U  // Event snapshot ambient temperature, int16, unit C
#define REG_UI_SNAPSHOT_IN_H2_PRESSURE_10X   0x0023U  // Event snapshot inlet H2 pressure in 0.1kPa
#define REG_UI_SNAPSHOT_BOTTLE_H2_PRESSURE_10X 0x0024U  // Event snapshot bottle H2 pressure in 0.1kPa
#define REG_UI_DEVICE_ID_HIGH                0x0025U  // Device ID high 16 bits
#define REG_UI_DEVICE_ID_LOW                 0x0026U  // Device ID low 16 bits
#define REG_UI_HARDWARE_VERSION              0x0027U  // Hardware version: major in high byte, minor in low byte
#define REG_UI_SOFTWARE_VERSION_HIGH         0x0028U  // Software version digits 0~3
#define REG_UI_SOFTWARE_VERSION_LOW          0x0029U  // Software version digits 4~7
#define MODBUS_INPUT_REGISTER_COUNT          0x002AU  // Input register span 0x0000~0x0029

/* Buffer sizes */
#define MODBUS_RX_BUFFER_SIZE    256
#define MODBUS_TX_BUFFER_SIZE    256
#define MODBUS_MIN_FRAME_LEN     4       // Addr + func + CRC(2)
#define MODBUS_MAX_FRAME_LEN     256
#define MODBUS_MAX_READ_INPUT_REGS MODBUS_INPUT_REGISTER_COUNT // Keep response inside local TX buffer

/* System command values */
typedef enum {
    CMD_SHUTDOWN = 0x55,        // Shutdown
    CMD_POWERON = 0xAA,         // Power on
    CMD_EMERGENCY_STOP = 0xCC,  // Emergency stop
    CMD_RESET = 0x66            // Reset
} SystemCommand;

/* Simplified system status values kept for internal command handling */
typedef enum {
    STATUS_INIT = 0,            // Init
    STATUS_STANDBY = 1,         // Standby
    STATUS_RUNNING = 2,         // Running
    STATUS_FAULT = 3            // Fault
} SystemStatus;

/* Simplified fault level values kept for internal command handling */
typedef enum {
    FAULT_NONE = 0,             // No fault
    FAULT_WARNING = 1,          // Warning
    FAULT_ERROR = 2             // Error
} FaultLevel;

/* Basic Modbus frame container */
typedef struct {
    uint8_t buffer[MODBUS_RX_BUFFER_SIZE];
    uint16_t length;
    uint8_t slave_address;
    uint8_t function_code;
} ModbusFrame;

/* Cached system data used for register mapping */
typedef struct {
    /* Holding registers, readable and writable */
    uint16_t system_control;    // System command
    uint16_t request_power;     // Requested power, 0~3000W

    /* Extra holding registers, writable only in this design */
    uint16_t inlet_valve_in;
    uint16_t exhaust_valve_in;
    uint16_t fan_ctrl;
    uint16_t dcdc_ctrl;

    /* Input registers, read only */
    uint16_t system_status;     // System status
    uint16_t fault_level;       // Fault level
    uint16_t output_power;      // Output power, 0~3500W
    uint16_t system_voltage;    // System voltage, raw value x10
    uint16_t system_current;    // System current, raw value x10
    uint16_t stack_voltage;     // Stack voltage, raw value x10
    uint16_t stack_current;     // Stack current, raw value x10
    int16_t stack_temp;         // Stack temperature, unit C
    uint16_t hydrogen_pressure; // Hydrogen pressure, unit kPa
    uint16_t fan_opening;       // Fan opening, 0~100%%
    uint16_t inlet_valve;       // Inlet valve state, 0 off, 1 on
    uint16_t exhaust_valve;     // Exhaust valve state, 0 off, 1 on
    uint16_t fault_code1;       // Fault code 1
    uint16_t fault_code2;       // Fault code 2
} SystemData;

extern volatile uint8_t modbus_frame_ready;
extern SystemData sys_data;
extern uint8_t modbus_slave_address;

/* Public APIs */
void ModbusRTU_Simple_Init(uint8_t slave_address);
void SerialProtocol_Simple_ProcessByte(uint8_t byte);
void HyBMS_Simple_Callback(void);
void Modbus_Reset_Rx_Buffer(void);
void update_system_data(void);

#endif
