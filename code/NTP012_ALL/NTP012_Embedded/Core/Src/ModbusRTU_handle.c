#include "ModbusRTU_handle.h"
#include <stddef.h>

#include "control_diagnostic.h"
#include "control_state_machine.h"
#include "dcConfig.h"
#include "DCDC_TEST_Driver.h"

/* Modbus RTU core for USART1 RS485. */

#define MODBUS_DIAG_REGISTER_VERSION 4U

volatile uint8_t modbus_frame_ready = 0;
SystemData sys_data;
uint8_t modbus_slave_address = 0x01;
extern uint16_t FAN_Duty_Data;
uint8_t DCDC_Test_Contrl_Flag = 0;

static uint8_t rx_buffer[MODBUS_RX_BUFFER_SIZE];
static uint16_t rx_index = 0;
static ModbusFrame received_frame;
static uint8_t pending_response_buffer[MODBUS_TX_BUFFER_SIZE];
static uint8_t pending_response_length = 0U;
static uint16_t ui_inject_enable = 0U;
static uint16_t ui_inject_registers[REG_UI_INJECT_REGISTER_COUNT];
static uint8_t ui_inject_dirty = 0U;

static uint16_t ModbusGetValveStatusBits(const StateMachineOutput *stateOutput);
static uint16_t ModbusGetDeviceIdHigh(void);
static uint16_t ModbusGetDeviceIdLow(void);
static uint16_t ModbusGetHardwareVersion(void);
static uint16_t ModbusParseSoftwareVersionPart(uint8_t startIndex);
static uint8_t ModbusIsControlHoldingRange(uint16_t startAddr, uint16_t regCount);
static uint8_t ModbusIsUiInjectHoldingRange(uint16_t startAddr, uint16_t regCount);
static uint16_t ModbusGetHoldingRegisterValue(uint16_t regAddr);
static uint8_t ModbusValidateHoldingRegisterValue(uint16_t regAddr, uint16_t regValue);
static void ModbusSetHoldingRegisterValue(uint16_t regAddr, uint16_t regValue);
static uint16_t ModbusGetUiLiveRegisterValue(uint16_t regAddr,
                                             const DiagnosticInfo *diagnosticInfo,
                                             const StateMachineOutput *stateOutput);
static uint16_t ModbusGetUiRegisterValue(uint16_t regAddr,
                                         const DiagnosticInfo *diagnosticInfo,
                                         const StateMachineOutput *stateOutput);
static void ModbusSyncUiInjectRegisters(void);
static void execute_system_command(SystemCommand cmd);

/* Reset the temporary RX assembly buffer. */
void Modbus_Reset_Rx_Buffer(void)
{
    rx_index = 0;
    memset(rx_buffer, 0, MODBUS_RX_BUFFER_SIZE);
}

/* Initialize Modbus slave context and cached data. */
void ModbusRTU_Simple_Init(uint8_t slave_address)
{
    modbus_slave_address = slave_address;
    Modbus_Reset_Rx_Buffer();
    modbus_frame_ready = 0;
    pending_response_length = 0U;
    ui_inject_enable = 0U;
    ui_inject_dirty = 0U;
    memset(ui_inject_registers, 0, sizeof(ui_inject_registers));

    
    memset(&sys_data, 0, sizeof(SystemData));
    sys_data.system_status = STATUS_INIT;
    sys_data.fault_level = FAULT_NONE;
    sys_data.system_control = 0x0000;
    sys_data.request_power = 0;
}

/* Calculate CRC16 for a Modbus RTU frame. */
uint16_t modbus_crc16(uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; i++)
    {
        crc ^= (uint16_t)data[i];
        for (uint8_t j = 0; j < 8; j++)
        {
            if (crc & 0x0001U)
            {
                crc >>= 1;
                crc ^= 0xA001U;
            }
            else
            {
                crc >>= 1;
            }
        }
    }
    return crc;
}

/* Decide whether the current RX bytes already form a full frame. */
uint8_t check_frame_complete(uint8_t *buffer, uint16_t length)
{
    if (length < MODBUS_MIN_FRAME_LEN)
    {
        return 0U;
    }

    if ((buffer[0] != modbus_slave_address) && (buffer[0] != 0xFFU))
    {
        Modbus_Reset_Rx_Buffer();
        return 0U;
    }

    switch (buffer[1])
    {
    case 0x03:
    case 0x04:
        return (length >= 8U) ? 1U : 0U;

    case 0x10:
        if (length < 7U)
        {
            return 0U;
        }
        return (length >= (uint16_t)(9U + buffer[6])) ? 1U : 0U;

    default:
        return 1U;
    }
}

/* Feed one received byte into the frame assembler. */
void SerialProtocol_Simple_ProcessByte(uint8_t byte)
{
    
    if (rx_index >= MODBUS_RX_BUFFER_SIZE)
    {
        Modbus_Reset_Rx_Buffer();
    }

    
    rx_buffer[rx_index++] = byte;

    
    if (check_frame_complete(rx_buffer, rx_index) != 0U)
    {
        if ((modbus_frame_ready == 0U) && (pending_response_length == 0U))
        {
            memcpy(received_frame.buffer, rx_buffer, rx_index);
            received_frame.length = rx_index;
            received_frame.slave_address = rx_buffer[0];
            received_frame.function_code = rx_buffer[1];
            modbus_frame_ready = 1U;
        }

        
        Modbus_Reset_Rx_Buffer();
    }
}

/* Apply system command side effects used by holding-register writes. */
static void execute_system_command(SystemCommand cmd)
{
    switch (cmd)
    {
    case CMD_SHUTDOWN:
        sys_data.system_status = STATUS_STANDBY;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_Start = 3;
        break;
    case CMD_POWERON:
        sys_data.system_status = STATUS_RUNNING;
        BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        ui_reset_reason = UI_RESET_REASON_NONE;
        System_Start = 1;
        break;
    case CMD_EMERGENCY_STOP:
        sys_data.system_status = STATUS_FAULT;
        sys_data.fault_level = FAULT_ERROR;
        ui_reset_reason = UI_RESET_REASON_EMERGENCY_STOP;
        BAT_realtimeInfo.systemStatus = SYSTEM_PROTECT_SHUTDOWN;
        break;
    case CMD_RESET:
        sys_data.system_status = STATUS_INIT;
        sys_data.fault_level = FAULT_NONE;
        sys_data.fault_code1 = 0U;
        sys_data.fault_code2 = 0U;
        ui_reset_reason = UI_RESET_REASON_CMD_RESET;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN; 
        System_Start = 1;
        break;
    default:
        break;
    }
}

static uint16_t ModbusGetValveStatusBits(const StateMachineOutput *stateOutput)
{
    uint16_t value = 0U;

    if (stateOutput == NULL)
    {
        return 0U;
    }

    if (stateOutput->h2InletValveOn != 0U)
    {
        value |= 0x0001U;
    }

    if (stateOutput->purgeValveOn != 0U)
    {
        value |= 0x0002U;
    }

    return value;
}

static uint16_t ModbusGetDeviceIdHigh(void)
{
    const uint32_t uidWord0 = HAL_GetUIDw0();
    return (uint16_t)((uidWord0 >> 16U) & 0xFFFFU);
}

static uint16_t ModbusGetDeviceIdLow(void)
{
    const uint32_t uidWord0 = HAL_GetUIDw0();
    return (uint16_t)(uidWord0 & 0xFFFFU);
}

static uint16_t ModbusGetHardwareVersion(void)
{
#if defined(NT20AUI_V2_1)
    return 0x0201U;
#elif defined(NT20AUI_V2_0)
    return 0x0200U;
#elif defined(NT30AUDI_V2_1)
    return 0x0201U;
#elif defined(NT30AUDI_V2_0)
    return 0x0200U;
#elif defined(NT30AUDI_V1_0)
    return 0x0100U;
#else
    return 0x0000U;
#endif
}

static uint16_t ModbusParseSoftwareVersionPart(uint8_t startIndex)
{
    uint16_t value = 0U;
    uint8_t index = 0U;

    while (index < 4U)
    {
        const char ch = FCU_VER[startIndex + index];

        if ((ch < '0') || (ch > '9'))
        {
            break;
        }

        value = (uint16_t)((value * 10U) + (uint16_t)(ch - '0'));
        index++;
    }

    return value;
}

static uint8_t ModbusIsControlHoldingRange(uint16_t startAddr, uint16_t regCount)
{
    if ((regCount == 0U) || (startAddr > REG_HOLDING_CONTROL_END))
    {
        return 0U;
    }

    return (regCount <= (uint16_t)(REG_HOLDING_CONTROL_END - startAddr + 1U)) ? 1U : 0U;
}

static uint8_t ModbusIsUiInjectHoldingRange(uint16_t startAddr, uint16_t regCount)
{
    if ((regCount == 0U) || (startAddr < REG_UI_INJECT_ENABLE) || (startAddr > REG_UI_INJECT_END))
    {
        return 0U;
    }

    return (regCount <= (uint16_t)(REG_UI_INJECT_END - startAddr + 1U)) ? 1U : 0U;
}

static uint16_t ModbusGetHoldingRegisterValue(uint16_t regAddr)
{
    switch (regAddr)
    {
    case REG_SYS_CONTROL:
        return sys_data.system_control;
    case REG_SYS_REQUEST_POWER:
        return sys_data.request_power;
    case REG_INLET_VALVE_CONTRL:
        return sys_data.inlet_valve_in;
    case REG_EXHAUST_VALVE_CONTRL:
        return sys_data.exhaust_valve_in;
    case REG_FAN_CONTRL:
        return sys_data.fan_ctrl;
    case REG_DCDC_CONTRL:
        return sys_data.dcdc_ctrl;
    case REG_UI_INJECT_ENABLE:
        return ui_inject_enable;
    default:
        if ((regAddr >= REG_UI_INJECT_START) && (regAddr <= REG_UI_INJECT_END))
        {
            return ui_inject_registers[regAddr - REG_UI_INJECT_START];
        }
        return 0U;
    }
}

static uint8_t ModbusValidateHoldingRegisterValue(uint16_t regAddr, uint16_t regValue)
{
    switch (regAddr)
    {
    case REG_SYS_CONTROL:
        return (((regValue == 0x55U) || (regValue == 0xAAU) ||
                 (regValue == 0xCCU) || (regValue == 0x66U)) ? 1U : 0U);
    case REG_SYS_REQUEST_POWER:
        return (regValue <= 3000U) ? 1U : 0U;
    case REG_INLET_VALVE_CONTRL:
    case REG_EXHAUST_VALVE_CONTRL:
    case REG_FAN_CONTRL:
    case REG_DCDC_CONTRL:
        return 1U;
    case REG_UI_INJECT_ENABLE:
        return (regValue <= 1U) ? 1U : 0U;
    default:
        if ((regAddr >= REG_UI_INJECT_START) && (regAddr <= REG_UI_INJECT_END))
        {
            return 1U;
        }
        return 0U;
    }
}

static void ModbusSetHoldingRegisterValue(uint16_t regAddr, uint16_t regValue)
{
    switch (regAddr)
    {
    case REG_SYS_CONTROL:
        sys_data.system_control = regValue;
        execute_system_command((SystemCommand)regValue);
        break;
    case REG_SYS_REQUEST_POWER:
        sys_data.request_power = regValue;
        break;
    case REG_INLET_VALVE_CONTRL:
        sys_data.inlet_valve_in = regValue;
        if (regValue != 0U)
        {
            HSD_H2in_ctrl_ENABLE;
        }
        else
        {
            HSD_H2in_ctrl_DISABLE;
        }
        break;
    case REG_EXHAUST_VALVE_CONTRL:
        sys_data.exhaust_valve_in = regValue;
        if (regValue != 0U)
        {
            HSD_H2out_ctrl_ENABLE;
        }
        else
        {
            HSD_H2out_ctrl_DISABLE;
        }
        break;
    case REG_FAN_CONTRL:
        sys_data.fan_ctrl = regValue;
        PWM_SETState(PWM_FAN_ctrl1, 25000U, regValue, 1U);
        break;
    case REG_DCDC_CONTRL:
        sys_data.dcdc_ctrl = regValue;
        DCDC_Test_Contrl_Flag = 1U;
        break;
    case REG_UI_INJECT_ENABLE:
        ui_inject_enable = (regValue != 0U) ? 1U : 0U;
        if (ui_inject_enable == 0U)
        {
            ui_inject_dirty = 0U;
        }
        break;
    default:
        if ((regAddr >= REG_UI_INJECT_START) && (regAddr <= REG_UI_INJECT_END))
        {
            ui_inject_registers[regAddr - REG_UI_INJECT_START] = regValue;
            ui_inject_dirty = 1U;
        }
        break;
    }
}

/* Map one compact UI register address to the current exported live value. */
static uint16_t ModbusGetUiLiveRegisterValue(uint16_t regAddr,
                                             const DiagnosticInfo *diagnosticInfo,
                                             const StateMachineOutput *stateOutput)
{
    if ((diagnosticInfo == NULL) || (stateOutput == NULL))
    {
        return 0U;
    }

    switch (regAddr)
    {
    case REG_UI_PAYLOAD_VERSION:
        return MODBUS_DIAG_REGISTER_VERSION;
    case REG_UI_CURRENT_STATUS:
        return diagnosticInfo->currentStatus;
    case REG_UI_LAST_STATUS:
        return diagnosticInfo->lastStatus;
    case REG_UI_SEVERITY:
        return diagnosticInfo->severity;
    case REG_UI_SYSTEM_VOLTAGE_10X:
        return sys_data.system_voltage;
    case REG_UI_SYSTEM_CURRENT_10X:
        return sys_data.system_current;
    case REG_UI_STACK_VOLTAGE_10X:
        return sys_data.stack_voltage;
    case REG_UI_STACK_CURRENT_10X:
        return sys_data.stack_current;
    case REG_UI_STACK_TEMP_C:
        return (uint16_t)sys_data.stack_temp;
    case REG_UI_IN_H2_PRESSURE_KPA:
        return sys_data.hydrogen_pressure;
    case REG_UI_FAN_DUTY_PCT:
        return sys_data.fan_opening;
    case REG_UI_VALVE_STATUS_BITS:
        return ModbusGetValveStatusBits(stateOutput);
    case REG_UI_CURRENT_FAULT_CODE:
        return diagnosticInfo->activeBugNumber;
    case REG_UI_LAST_FAULT_CODE:
        return diagnosticInfo->lastBugNumber;
    case REG_UI_DCDC_FAULT_CODE:
        return diagnosticInfo->dcdcFaultCode;
    case REG_UI_PROTECT_SOURCE:
        return diagnosticInfo->protectId;
    case REG_UI_PROTECTION_TRIGGER_COUNT:
        return diagnosticInfo->triggerCount;
    case REG_UI_SENSOR_SELF_CHECK_BITS:
        return ui_sensor_self_check_bits;
    case REG_UI_START_CONDITION_BITS:
        return ui_start_condition_bits;
    case REG_UI_START_BLOCK_REASON:
        return ui_start_block_reason;
    case REG_UI_RESET_REASON:
        return ui_reset_reason;
    case REG_UI_STATE_MACHINE_STATE:
        return stateOutput->state;
    case REG_UI_STATE_MACHINE_LAST:
        return stateOutput->lastState;
    case REG_UI_DCDC_ENABLE:
        return stateOutput->dcdcEnable;
    case REG_UI_DCDC_TARGET_VOLTAGE_10X:
        return stateOutput->dcdcTargetV10x;
    case REG_UI_DCDC_TARGET_CURRENT_10X:
        return stateOutput->dcdcTargetI10x;
    case REG_UI_EVENT_TICK_HIGH:
        return (uint16_t)((diagnosticInfo->tickMs >> 16U) & 0xFFFFU);
    case REG_UI_EVENT_TICK_LOW:
        return (uint16_t)(diagnosticInfo->tickMs & 0xFFFFU);
    case REG_UI_SNAPSHOT_PILE_VOLTAGE_10X:
        return diagnosticInfo->pileVoltage10x;
    case REG_UI_SNAPSHOT_PILE_CURRENT_10X:
        return diagnosticInfo->pileCurrent10x;
    case REG_UI_SNAPSHOT_DC_VOLTAGE_10X:
        return diagnosticInfo->dcVoltage10x;
    case REG_UI_SNAPSHOT_DC_CURRENT_10X:
        return diagnosticInfo->dcCurrent10x;
    case REG_UI_SNAPSHOT_PILE_TEMP_C:
        return (uint16_t)diagnosticInfo->pileTempC;
    case REG_UI_SNAPSHOT_DC_TEMP_C:
        return (uint16_t)diagnosticInfo->dcTempC;
    case REG_UI_SNAPSHOT_ENV_TEMP_C:
        return (uint16_t)diagnosticInfo->envTempC;
    case REG_UI_SNAPSHOT_IN_H2_PRESSURE_10X:
        return diagnosticInfo->inH2Pressure10x;
    case REG_UI_SNAPSHOT_BOTTLE_H2_PRESSURE_10X:
        return diagnosticInfo->bottleH2Pressure10x;
    case REG_UI_DEVICE_ID_HIGH:
        return ModbusGetDeviceIdHigh();
    case REG_UI_DEVICE_ID_LOW:
        return ModbusGetDeviceIdLow();
    case REG_UI_HARDWARE_VERSION:
        return ModbusGetHardwareVersion();
    case REG_UI_SOFTWARE_VERSION_HIGH:
        return ModbusParseSoftwareVersionPart(0U);
    case REG_UI_SOFTWARE_VERSION_LOW:
        return ModbusParseSoftwareVersionPart(4U);
    default:
        return 0U;
    }
}

/* Map one compact UI register address to the currently visible value. */
static uint16_t ModbusGetUiRegisterValue(uint16_t regAddr,
                                         const DiagnosticInfo *diagnosticInfo,
                                         const StateMachineOutput *stateOutput)
{
    if ((ui_inject_enable != 0U) &&
        (regAddr >= REG_UI_CURRENT_STATUS) &&
        (regAddr < MODBUS_INPUT_REGISTER_COUNT))
    {
        return ui_inject_registers[regAddr - REG_UI_CURRENT_STATUS];
    }

    return ModbusGetUiLiveRegisterValue(regAddr, diagnosticInfo, stateOutput);
}

static void ModbusSyncUiInjectRegisters(void)
{
    DiagnosticInfo diagnosticInfo = {0U};
    StateMachineOutput stateOutput = {0U};
    uint16_t regAddr = 0U;

    DiagnosticGetInfo(&diagnosticInfo);
    StateMachineGetOutput(&stateOutput);

    for (regAddr = REG_UI_CURRENT_STATUS; regAddr < MODBUS_INPUT_REGISTER_COUNT; regAddr++)
    {
        ui_inject_registers[regAddr - REG_UI_CURRENT_STATUS] =
            ModbusGetUiLiveRegisterValue(regAddr, &diagnosticInfo, &stateOutput);
    }

    ui_inject_dirty = 0U;
}

/* Refresh live measurements used by the compact UI register map. */
void update_system_data(void)
{
    if (BAT_realtimeInfo.systemStatus == SYSTEM_SELF_TESTING)
    {
        sys_data.system_status = STATUS_INIT;
        sys_data.fault_level = FAULT_NONE;
    }
    else if ((BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY) ||
             (BAT_realtimeInfo.systemStatus == SYSTEM_STARTING))
    {
        sys_data.system_status = STATUS_STANDBY;
        sys_data.fault_level = FAULT_NONE;
    }
    else if (BAT_realtimeInfo.systemStatus == SYSTEM_RUNNING)
    {
        sys_data.system_status = STATUS_RUNNING;
        sys_data.fault_level = FAULT_NONE;
    }
    else if (BAT_realtimeInfo.systemStatus >= SYSTEM_PROTECT_SHUTDOWN)
    {
        sys_data.system_status = STATUS_FAULT;
        sys_data.fault_level = FAULT_ERROR;

        if (BAT_realtimeInfo.systemStatus == SYSTEM_ALARM)
        {
            sys_data.fault_level = FAULT_WARNING;
        }
    }

    extern uint16_t debug_step;
    extern SystemState_t system_state;
    extern float duty_cyclexx;
    (void)debug_step;
    (void)system_state;
    (void)duty_cyclexx;

    sys_data.output_power = DCDC_Current_OUT * DCDC_Voltage_OUT;
    sys_data.system_voltage = DCDC_Voltage_OUT * 10;
    sys_data.system_current = DCDC_Current_OUT * 10;
    sys_data.stack_voltage = DCDC_Voltage_IN * 10;
    sys_data.stack_current = DCDC_Current_IN * 10;
    sys_data.stack_temp = Pile_Temperature;
    sys_data.hydrogen_pressure = inH2Pressure;
    sys_data.fan_opening = FAN_Duty_Data;
    sys_data.fault_code1 = System_ParaStructure.BugNumber;
}

/* Parse one Modbus request and build the response payload without CRC. */
uint8_t process_modbus_request(uint8_t *request, uint16_t req_len, uint8_t *response)
{
    if ((request == NULL) || (response == NULL))
    {
        
        return 0U;
    }

    if (req_len < 2U)
    {
        
        return 0U;
    }

    
    if ((request[0] != modbus_slave_address) && (request[0] != 0xFFU))
    {
        return 0U; 
    }

    uint16_t crc_calc = modbus_crc16(request, req_len - 2U);
    uint16_t crc_received = (uint16_t)((request[req_len - 1U] << 8U) | request[req_len - 2U]);

    if (crc_calc != crc_received)
    {
        return 0U; 
    }

    uint8_t func_code = request[1];
    uint8_t response_len = 0U;

    switch (func_code)
    {
    case 0x03:
    { 
        uint16_t start_addr = (uint16_t)((request[2] << 8U) | request[3]);
        uint16_t reg_count = (uint16_t)((request[4] << 8U) | request[5]);

        if ((reg_count == 0U) ||
            ((((uint32_t)reg_count) * 2U) + 5U > MODBUS_TX_BUFFER_SIZE) ||
            ((ModbusIsControlHoldingRange(start_addr, reg_count) == 0U) &&
             (ModbusIsUiInjectHoldingRange(start_addr, reg_count) == 0U)))
        {
            response[0] = modbus_slave_address;
            response[1] = 0x83U;
            response[2] = 0x02U;
            return 3U;
        }

        response[0] = modbus_slave_address;
        response[1] = 0x03U;
        response[2] = (uint8_t)(reg_count * 2U);
        response_len = 3U;

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = ModbusGetHoldingRegisterValue(reg_addr);

            response[response_len++] = (uint8_t)((reg_value >> 8U) & 0xFFU);
            response[response_len++] = (uint8_t)(reg_value & 0xFFU);
        }
        break;
    }

    case 0x04:
    { 
        uint16_t start_addr = (uint16_t)((request[2] << 8U) | request[3]);
        uint16_t reg_count = (uint16_t)((request[4] << 8U) | request[5]);
        DiagnosticInfo diagnosticInfo = {0U};
        StateMachineOutput stateOutput = {0U};

        
        if ((reg_count == 0U) ||
            (reg_count > MODBUS_MAX_READ_INPUT_REGS) ||
            (start_addr >= MODBUS_INPUT_REGISTER_COUNT) ||
            (reg_count > (MODBUS_INPUT_REGISTER_COUNT - start_addr)))
        {
            
            response[0] = modbus_slave_address;
            response[1] = 0x84U;
            response[2] = 0x02U;
            return 3U;
        }

        
        DiagnosticGetInfo(&diagnosticInfo);
        StateMachineGetOutput(&stateOutput);

        response[0] = modbus_slave_address;
        response[1] = 0x04U;
        response[2] = (uint8_t)(reg_count * 2U);
        response_len = 3U;

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = ModbusGetUiRegisterValue(reg_addr, &diagnosticInfo, &stateOutput);

            response[response_len++] = (uint8_t)((reg_value >> 8U) & 0xFFU);
            response[response_len++] = (uint8_t)(reg_value & 0xFFU);
        }
        break;
    }

    case 0x10:
    {
        uint16_t start_addr = (uint16_t)((request[2] << 8U) | request[3]);
        uint16_t reg_count = (uint16_t)((request[4] << 8U) | request[5]);
        uint8_t byte_count = request[6];
        uint16_t reg_values[MODBUS_MAX_WRITE_HOLDING_REGS] = {0U};
        uint8_t write_success = 1U;
        uint8_t sync_ui_inject_before_write = 0U;

        if ((req_len < 9U) ||
            (reg_count == 0U) ||
            (reg_count > MODBUS_MAX_WRITE_HOLDING_REGS) ||
            (byte_count != (uint8_t)(reg_count * 2U)) ||
            (req_len != (uint16_t)(9U + byte_count)) ||
            ((ModbusIsControlHoldingRange(start_addr, reg_count) == 0U) &&
             (ModbusIsUiInjectHoldingRange(start_addr, reg_count) == 0U)))
        {
            response[0] = modbus_slave_address;
            response[1] = 0x90U;
            response[2] = 0x02U;
            return 3U;
        }

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            reg_values[i] = (uint16_t)((request[7U + i * 2U] << 8U) | request[8U + i * 2U]);
            if (ModbusValidateHoldingRegisterValue((uint16_t)(start_addr + i), reg_values[i]) == 0U)
            {
                write_success = 0U;
            }

            if ((start_addr + i == REG_UI_INJECT_ENABLE) &&
                (reg_values[i] != 0U) &&
                (ui_inject_enable == 0U) &&
                (ui_inject_dirty == 0U))
            {
                sync_ui_inject_before_write = 1U;
            }

            if (write_success == 0U)
            {
                break;
            }
        }

        if (write_success == 0U)
        {
            response[0] = modbus_slave_address;
            response[1] = 0x90U;
            response[2] = 0x03U;
            return 3U;
        }

        if (sync_ui_inject_before_write != 0U)
        {
            ModbusSyncUiInjectRegisters();
        }

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            uint16_t reg_addr = (uint16_t)(start_addr + i);
            uint16_t reg_value = reg_values[i];
            ModbusSetHoldingRegisterValue(reg_addr, reg_value);
        }

        response[0] = modbus_slave_address;
        response[1] = 0x10U;
        response[2] = request[2];
        response[3] = request[3];
        response[4] = request[4];
        response[5] = request[5];
        response_len = 6U;
        break;
    }

    default: 
        response[0] = modbus_slave_address;
        response[1] = (uint8_t)(func_code | 0x80U);
        response[2] = 0x01U;
        response_len = 3U;
        break;
    }

    return response_len;
}

/* Handle one completed Modbus frame in the main loop. */
void HyBMS_Simple_Callback(void)
{
    HAL_StatusTypeDef tx_status;

    if (pending_response_length > 0U)
    {
        tx_status = RS485_SendResponse_IT(pending_response_buffer, pending_response_length);
        if (tx_status == HAL_OK)
        {
            pending_response_length = 0U;
        }
        return;
    }

    if (modbus_frame_ready == 0U)
    {
        return;
    }

    uint8_t response[MODBUS_TX_BUFFER_SIZE];
    uint8_t response_len = 0U;

    
    response_len = process_modbus_request(received_frame.buffer, received_frame.length, response);

    
    if (response_len > 0U)
    {
        uint16_t crc = modbus_crc16(response, response_len);
        response[response_len++] = (uint8_t)(crc & 0xFFU);
        response[response_len++] = (uint8_t)((crc >> 8U) & 0xFFU);

        tx_status = RS485_SendResponse_IT(response, response_len);
        if (tx_status != HAL_OK)
        {
            memcpy(pending_response_buffer, response, response_len);
            pending_response_length = response_len;
        }
    }

    
    modbus_frame_ready = 0U;
}
