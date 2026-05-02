#include "ModbusRTU_handle.h"
#include <stddef.h>

#include "control_diagnostic.h"
#include "control_state_machine.h"
#include "dcConfig.h"
#include "DCDC_TEST_Driver.h"

/* Modbus RTU Í¨Ñ¶´¦ÀíÎÄ¼þ¡£
 * ±¾ÎÄ¼þ¸ºÔð USART1/RS485 ÊÕµ½ Modbus RTU ×Ö½ÚºóµÄ×éÖ¡¡¢CRC Ð£Ñé¡¢¶ÁÐ´¼Ä´æÆ÷´¦ÀíºÍÏìÓ¦·¢ËÍ¡£
 * µäÐÍµ÷ÓÃË³ÐòÎª£º
 * 1. ÉÏµçºóµ÷ÓÃ ModbusRTU_Simple_Init() ³õÊ¼»¯´ÓÕ¾µØÖ·ºÍ»º´æ¡£
 * 2. UART ½ÓÊÕÖÐ¶ÏÖð×Ö½Úµ÷ÓÃ SerialProtocol_Simple_ProcessByte()¡£
 * 3. Ö÷Ñ­»·µ÷ÓÃ HyBMS_Simple_Callback() ´¦ÀíÍêÕûÖ¡²¢·¢ËÍÏìÓ¦¡£
 * 4. ¹¦ÄÜÂë 0x04 ¶ÁÈ¡ÊäÈë¼Ä´æÆ÷Ê±£¬0x0000~0x000E ±£³Ö¾ÉÍøÒ³Êý¾Ý£¬0x0010 Æð·µ»ØÐÂÔöÕï¶Ï×Ö¶Î¡£
 */

#define MODBUS_DIAG_REGISTER_VERSION 1U /* Õï¶Ï¼Ä´æÆ÷±í°æ±¾£¬Ç°¶Ë¾Ý´ËÅÐ¶Ï×Ö¶Î²¼¾Ö */

/* È«ï¿½Ö±ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ */
volatile uint8_t modbus_frame_ready = 0;
SystemData sys_data;
uint8_t modbus_slave_address = 0x01;
extern uint16_t FAN_Duty_Data;
uint8_t DCDC_Test_Contrl_Flag = 0;

/* Ë½ï¿½Ð±ï¿½ï¿½ï¿½ */
static uint8_t rx_buffer[MODBUS_RX_BUFFER_SIZE];
static uint16_t rx_index = 0;
static ModbusFrame received_frame;

static uint16_t ModbusGetValveStatusBits(const StateMachineOutput *stateOutput); /* ´ò°ü·§ÃÅ¾µÏñÎ»Í¼ */
static uint16_t ModbusGetDiagnosticRegisterValue(uint16_t regAddr, const DiagnosticInfo *diagnosticInfo, const StateMachineOutput *stateOutput); /* »ñÈ¡Õï¶ÏÊäÈë¼Ä´æÆ÷Öµ */

/**
 * @brief  ï¿½ï¿½Î»ï¿½ï¿½ï¿½Õ»ï¿½ï¿½ï¿½ï¿½ï¿½
 * @retval ï¿½ï¿½
 */
void Modbus_Reset_Rx_Buffer(void)
{
    rx_index = 0;
    memset(rx_buffer, 0, MODBUS_RX_BUFFER_SIZE);
}

/**
 * @brief  ï¿½ï¿½Ê¼ï¿½ï¿½Modbus RTU
 * @param  slave_address: ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Õ¾ï¿½ï¿½Ö·
 * @retval ï¿½ï¿½
 */
void ModbusRTU_Simple_Init(uint8_t slave_address)
{
    modbus_slave_address = slave_address;
    Modbus_Reset_Rx_Buffer();
    modbus_frame_ready = 0;

    // ï¿½ï¿½Ê¼ï¿½ï¿½ÏµÍ³ï¿½ï¿½ï¿½ï¿½
    memset(&sys_data, 0, sizeof(SystemData));
    sys_data.system_status = STATUS_INIT;
    sys_data.fault_level = FAULT_NONE;
    sys_data.system_control = 0x0000;
    sys_data.request_power = 0;
}

/**
 * @brief  CRC16ï¿½ï¿½ï¿½ã£¨ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½ï¿½ï¿½ï¿½ã£?
 * @param  data: ï¿½ï¿½ï¿½Ý»ï¿½ï¿½ï¿½ï¿½ï¿½
 * @param  length: ï¿½ï¿½ï¿½Ý³ï¿½ï¿½ï¿½
 * @retval CRC16Öµ
 */
uint16_t modbus_crc16(uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; i++)
    {
        crc ^= (uint16_t)data[i];
        for (uint8_t j = 0; j < 8; j++)
        {
            if (crc & 0x0001)
            {
                crc >>= 1;
                crc ^= 0xA001;
            }
            else
            {
                crc >>= 1;
            }
        }
    }
    return crc;
}

/**
 * @brief  ï¿½ï¿½ï¿½Ö¡ï¿½Ç·ï¿½ï¿½ï¿½ï¿½ï¿?
 * @param  buffer: ï¿½ï¿½ï¿½Õ»ï¿½ï¿½ï¿½ï¿½ï¿½
 * @param  length: ï¿½Ñ½ï¿½ï¿½Õ³ï¿½ï¿½ï¿½
 * @retval 1:ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½ï¿½0:ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
 */
uint8_t check_frame_complete(uint8_t *buffer, uint16_t length)
{
    // ï¿½ï¿½Ð¡Ö¡ï¿½ï¿½ï¿½ï¿½ï¿?
    if (length < MODBUS_MIN_FRAME_LEN)
    {
        return 0;
    }

    // ï¿½ï¿½ï¿½ï¿½Ö·ï¿½Ç·ï¿½Æ¥ï¿½ä£¨ï¿½Ç±ï¿½ï¿½è£¬ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ç°ï¿½ï¿½ï¿½Ë£ï¿½
    if (buffer[0] != modbus_slave_address && buffer[0] != 0xFF)
    {
        // ï¿½ï¿½ï¿½Ç·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ã»ï¿½ï¿½ï¿½ï¿½ï¿½
        Modbus_Reset_Rx_Buffer();
        return 0; // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ú´ï¿½ï¿½ï¿½Ê±ï¿½ï¿½ï¿½ï¿½
    }

    // ï¿½ï¿½ï¿½Ú¹Ì¶ï¿½ï¿½ï¿½ï¿½ÈµÄ¹ï¿½ï¿½ï¿½ï¿½ë£¬ï¿½ï¿½ï¿½ï¿½Ç·ï¿½ïµ½Ô¤ï¿½Ú³ï¿½ï¿½ï¿½
    uint8_t func_code = buffer[1];

    // ï¿½ï¿½ï¿½Ý¹ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ð¶ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
    switch (func_code)
    {
    case 0x03: // ï¿½ï¿½ï¿½ï¿½ï¿½Ö¼Ä´ï¿½ï¿½ï¿½
    case 0x04: // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ä´ï¿½ï¿½ï¿?
    case 0x10: // Ð´ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö¼Ä´ï¿½ï¿½ï¿½
        // ï¿½Ì¶ï¿½8ï¿½Ö½Ú£ï¿½ï¿½ï¿½Ö·1+ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½1+ï¿½ï¿½ï¿½ï¿½4+CRC2
        return (length >= 8);

    default:
        // ï¿½ï¿½Ö§ï¿½ÖµÄ¹ï¿½ï¿½ï¿½ï¿½ë£¬ï¿½Þ·ï¿½ï¿½Ð¶Ï³ï¿½ï¿½ï¿½
        // ï¿½ï¿½ï¿½Ô·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½È»ï¿½ï¿½ï¿½Ú´ï¿½ï¿½ï¿½Ê±ï¿½ï¿½ï¿½ï¿½ï¿½ì³£ï¿½ï¿½Ó¦
        return 1;
    }
}

/**
 * @brief  ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Õµï¿½ï¿½ï¿½ï¿½Ö½Ú£ï¿½ï¿½ï¿½UARTï¿½Ð¶ï¿½ï¿½Ðµï¿½ï¿½Ã£ï¿½
 * @param  byte: ï¿½ï¿½ï¿½Õµï¿½ï¿½ï¿½ï¿½Ö½ï¿½
 * @retval ï¿½ï¿½
 */
void SerialProtocol_Simple_ProcessByte(uint8_t byte)
{
    // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿?
    if (rx_index >= MODBUS_RX_BUFFER_SIZE)
    {
        Modbus_Reset_Rx_Buffer();
    }

    // ï¿½æ´¢ï¿½Ö½ï¿½
    rx_buffer[rx_index++] = byte;

    // ï¿½ï¿½ï¿½ï¿½Ç·ï¿½ï¿½Õµï¿½ï¿½ï¿½ï¿½ï¿½Ö?
    if (check_frame_complete(rx_buffer, rx_index))
    {
        // ï¿½ï¿½ï¿½Æµï¿½ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½á¹¹
        memcpy(received_frame.buffer, rx_buffer, rx_index);
        received_frame.length = rx_index;
        received_frame.slave_address = rx_buffer[0];
        received_frame.function_code = rx_buffer[1];

        // ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö¾
        modbus_frame_ready = 1;

        // ï¿½ï¿½ï¿½Ã½ï¿½ï¿½Õ»ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½×¼ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ò»Ö¡
        Modbus_Reset_Rx_Buffer();
    }
}

/**
 * @brief  Ö´ï¿½ï¿½ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
 * @param  cmd: ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
 * @retval ï¿½ï¿½
 */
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
        System_Start = 1;
        break;
    case CMD_EMERGENCY_STOP:
        sys_data.system_status = STATUS_FAULT;
        sys_data.fault_level = FAULT_ERROR;
        BAT_realtimeInfo.systemStatus = SYSTEM_PROTECT_SHUTDOWN;
        break;
    case CMD_RESET:
        sys_data.system_status = STATUS_INIT;
        sys_data.fault_level = FAULT_NONE;
        sys_data.fault_code1 = 0;
        sys_data.fault_code2 = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN; // need add dcdc,fan reset
        System_Start = 1;
        break;
    }
}

/* ´ò°ü·§ÃÅ¾µÏñ×´Ì¬£¬bit0 ±íÊ¾½øÇâ·§£¬bit1 ±íÊ¾ÅÅÇâ·§¡£ */
static uint16_t ModbusGetValveStatusBits(const StateMachineOutput *stateOutput)
{
    uint16_t value = 0U;

    if (stateOutput == NULL)
    {
        /* ¸úÅÜÊä³öÎª¿ÕËµÃ÷×´Ì¬»ú¾µÏñÉÐÎ´³õÊ¼»¯£¬·µ»Ø 0 ±ÜÃâÇ°¶ËÎóÅÐ·§ÃÅ´ò¿ª¡£ */
        return 0U;
    }

    if (stateOutput->h2InletValveOn != 0U)
    {
        /* bit0 ¹Ì¶¨¸ø½øÇâ·§£¬±ãÓÚÍøÒ³°´Î»½âÎö¡£ */
        value |= 0x0001U;
    }

    if (stateOutput->purgeValveOn != 0U)
    {
        /* bit1 ¹Ì¶¨¸øÅÅÇâ/´µÉ¨·§£¬ºóÐøÐÂÔö·§ÃÅÊ±¼ÌÐøÏò¸ßÎ»À©Õ¹¡£ */
        value |= 0x0002U;
    }

    return value;
}

/* »ñÈ¡ÐÂÔöÕï¶ÏÊäÈë¼Ä´æÆ÷Öµ£¬ËùÓÐ×Ö¶Î¾ùÎªÖ»¶Á¿ìÕÕ»ò¸úÅÜ¾µÏñ¡£ */
static uint16_t ModbusGetDiagnosticRegisterValue(uint16_t regAddr, const DiagnosticInfo *diagnosticInfo, const StateMachineOutput *stateOutput)
{
    uint16_t value = 0U;

    if ((diagnosticInfo == NULL) || (stateOutput == NULL))
    {
        /* Õï¶Ï¿ìÕÕ»ò×´Ì¬¾µÏñÎª¿ÕÊ±·µ»Ø 0£¬±ÜÃâ Modbus ¶ÁÇëÇó·ÃÎÊ·Ç·¨µØÖ·¡£ */
        return 0U;
    }

    switch (regAddr)
    {
    case REG_DIAG_PAYLOAD_VERSION:
        value = MODBUS_DIAG_REGISTER_VERSION;
        break;
    case REG_DIAG_CURRENT_STATUS:
        value = diagnosticInfo->currentStatus;
        break;
    case REG_DIAG_LAST_STATUS:
        value = diagnosticInfo->lastStatus;
        break;
    case REG_DIAG_ACTIVE_BUG_NUMBER:
        value = diagnosticInfo->activeBugNumber;
        break;
    case REG_DIAG_LAST_BUG_NUMBER:
        value = diagnosticInfo->lastBugNumber;
        break;
    case REG_DIAG_DCDC_FAULT_CODE:
        value = diagnosticInfo->dcdcFaultCode;
        break;
    case REG_DIAG_SEVERITY:
        value = diagnosticInfo->severity;
        break;
    case REG_DIAG_PROTECT_ID:
        value = diagnosticInfo->protectId;
        break;
    case REG_DIAG_TRIGGER_COUNT:
        value = diagnosticInfo->triggerCount;
        break;
    case REG_DIAG_TICK_HIGH:
        /* 32 Î»Ê±¼ä´Á²ð³É¸ßµÍÁ½¸ö¼Ä´æÆ÷£¬Ç°¶Ë°´ÎÞ·ûºÅ 32 Î»Æ´»ØºÁÃëÖµ¡£ */
        value = (uint16_t)((diagnosticInfo->tickMs >> 16U) & 0xFFFFU);
        break;
    case REG_DIAG_TICK_LOW:
        value = (uint16_t)(diagnosticInfo->tickMs & 0xFFFFU);
        break;
    case REG_DIAG_PILE_VOLTAGE_10X:
        value = diagnosticInfo->pileVoltage10x;
        break;
    case REG_DIAG_PILE_CURRENT_10X:
        value = diagnosticInfo->pileCurrent10x;
        break;
    case REG_DIAG_DC_VOLTAGE_10X:
        value = diagnosticInfo->dcVoltage10x;
        break;
    case REG_DIAG_DC_CURRENT_10X:
        value = diagnosticInfo->dcCurrent10x;
        break;
    case REG_DIAG_PILE_TEMP_C:
        value = (uint16_t)diagnosticInfo->pileTempC;
        break;
    case REG_DIAG_DC_TEMP_C:
        value = (uint16_t)diagnosticInfo->dcTempC;
        break;
    case REG_DIAG_ENV_TEMP_C:
        value = (uint16_t)diagnosticInfo->envTempC;
        break;
    case REG_DIAG_IN_H2_PRESSURE_10X:
        value = diagnosticInfo->inH2Pressure10x;
        break;
    case REG_DIAG_BOTTLE_H2_PRESSURE_10X:
        value = diagnosticInfo->bottleH2Pressure10x;
        break;
    case REG_DIAG_FAN_DUTY_PCT:
        value = stateOutput->fanDutyPct;
        break;
    case REG_DIAG_VALVE_STATUS_BITS:
        value = ModbusGetValveStatusBits(stateOutput);
        break;
    case REG_DIAG_STATE_MACHINE_STATE:
        value = stateOutput->state;
        break;
    case REG_DIAG_STATE_MACHINE_LAST:
        value = stateOutput->lastState;
        break;
    case REG_DIAG_LEGACY_STATUS:
        value = stateOutput->legacyStatus;
        break;
    case REG_DIAG_LEGACY_LAST_STATUS:
        value = stateOutput->legacyLastStatus;
        break;
    case REG_DIAG_DCDC_ENABLE:
        value = stateOutput->dcdcEnable;
        break;
    case REG_DIAG_DCDC_TARGET_VOLTAGE_10X:
        value = stateOutput->dcdcTargetV10x;
        break;
    case REG_DIAG_DCDC_TARGET_CURRENT_10X:
        value = stateOutput->dcdcTargetI10x;
        break;
    default:
        /* Î´¶¨ÒåÕï¶Ï¼Ä´æÆ÷Í³Ò»·µ»Ø 0£¬±£³Ö Modbus ¶ÁÁ¬ÐøµØÖ·Ê±µÄ¼æÈÝÐÔ¡£ */
        value = 0U;
        break;
    }

    return value;
}

/**
 * @brief  ï¿½ï¿½È¡ï¿½ï¿½ï¿½ï¿½Ä´ï¿½ï¿½ï¿½Ö?
 * @param  reg_addr: ï¿½Ä´ï¿½ï¿½ï¿½ï¿½ï¿½Ö·
 * @retval ï¿½Ä´ï¿½ï¿½ï¿½Öµ
 */
static uint16_t get_input_register_value(uint16_t reg_addr, const DiagnosticInfo *diagnosticInfo, const StateMachineOutput *stateOutput)
{
    uint16_t value = 0;

    switch (reg_addr)
    {
    case REG_SYS_STATUS:
        value = sys_data.system_status;
        break;
    case REG_FAULT_LEVEL:
        value = sys_data.fault_level;
        break;
    case REG_OUTPUT_POWER:
        value = sys_data.output_power;
        break;
    case REG_SYS_VOLTAGE:
        value = sys_data.system_voltage;
        break;
    case REG_SYS_CURRENT:
        value = sys_data.system_current;
        break;
    case REG_STACK_VOLTAGE:
        value = sys_data.stack_voltage;
        break;
    case REG_STACK_CURRENT:
        value = sys_data.stack_current;
        break;
    case REG_STACK_TEMP:
        value = (uint16_t)sys_data.stack_temp;
        break;
    case REG_HYDROGEN_PRESSURE:
        value = sys_data.hydrogen_pressure;
        break;
    case REG_FAN_OPENING:
        value = sys_data.fan_opening;
        break;
    case REG_BLOWER_OPENING:
        value = sys_data.blower_opening;
        break;
    case REG_INLET_VALVE_STAT:
        sys_data.inlet_valve = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_5);
        value = sys_data.inlet_valve;
        break;
    case REG_EXHAUST_VALVE_STAT:
        sys_data.exhaust_valve = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_6);
        value = sys_data.exhaust_valve;
        break;
    case REG_FAULT_CODE1:
        value = sys_data.fault_code1;
        break;
    case REG_FAULT_CODE2:
        value = sys_data.fault_code2;
        break;
    default:
        /* ¾ÉÍøÒ³Ö»¶ÁÈ¡ 0x0000~0x000E£»0x0010 Æð½»¸øÕï¶Ï¼Ä´æÆ÷Çø´¦Àí¡£ */
        value = ModbusGetDiagnosticRegisterValue(reg_addr, diagnosticInfo, stateOutput);
        break;
    }

    return value;
}

/**
 * @brief  ï¿½ï¿½ï¿½ï¿½ÏµÍ³ï¿½ï¿½ï¿½Ý£ï¿½ï¿½ï¿½ï¿½ï¿½Ä´ï¿½ï¿½ï¿½ï¿½ï¿?
 * @retval ï¿½ï¿½
 * @note
 */
void update_system_data(void)
{
    if (BAT_realtimeInfo.systemStatus == SYSTEM_SELF_TESTING)
    {
        sys_data.system_status = STATUS_INIT;
        sys_data.fault_level = FAULT_NONE;
    }
    else if (BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY || BAT_realtimeInfo.systemStatus == SYSTEM_STARTING)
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

    sys_data.output_power = DCDC_Current_OUT * DCDC_Voltage_OUT;
    sys_data.system_voltage = DCDC_Voltage_OUT * 10;
    sys_data.system_current = DCDC_Current_OUT * 10;
    sys_data.stack_voltage = DCDC_Voltage_IN * 10;
    sys_data.stack_current = DCDC_Current_IN * 10;

     sys_data.stack_temp = Pile_Temperature;

    sys_data.hydrogen_pressure = inH2Pressure;

     sys_data.fan_opening = FAN_Duty_Data;

    sys_data.blower_opening =system_state;// FIXEME: 
		
		sys_data.fault_code1 = System_ParaStructure.BugNumber;
}

/**
 * @brief  ï¿½ï¿½ï¿½ï¿½Modbusï¿½ï¿½ï¿½ï¿½
 * @param  request: ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
 * @param  req_len: ï¿½ï¿½ï¿½ï¿½Ö¡ï¿½ï¿½ï¿½ï¿½
 * @param  response: ï¿½ï¿½Ó¦ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
 * @retval ï¿½ï¿½Ó¦ï¿½ï¿½ï¿½Ý³ï¿½ï¿½È£ï¿½ï¿½ï¿½ï¿½ï¿½CRCï¿½ï¿½
 */
uint8_t process_modbus_request(uint8_t *request, uint16_t req_len, uint8_t *response)
{
    if ((request == NULL) || (response == NULL))
    {
        /* Modbus ´¦ÀíÈë¿ÚÓÉÖÐ¶Ï»º´æÇý¶¯£¬¿ÕÖ¸ÕëËµÃ÷µ÷ÓÃÁ´Òì³££¬Ö±½Ó¶ªÖ¡±ÜÃâ·ÃÎÊ·Ç·¨µØÖ·¡£ */
        return 0U;
    }

    if (req_len < 2U)
    {
        /* Ö¡³¤¶È²»×ãÒÔÐ¯´ø CRC Ê±²»ÄÜ¼ÌÐøÈ¡µØÖ·ºÍ¹¦ÄÜÂë£¬·ÀÖ¹¶ÌÖ¡Ô½½ç·ÃÎÊ¡£ */
        return 0U;
    }

    // ï¿½ï¿½ï¿½ï¿½Ö·
    if (request[0] != modbus_slave_address && request[0] != 0xFF)
    {
        return 0; // ï¿½ï¿½ï¿½Ç·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö¡
    }

    uint16_t crc_calc = modbus_crc16(request, req_len - 2);
    uint16_t crc_received = (request[req_len - 1] << 8) | request[req_len - 2];

    if (crc_calc != crc_received)
    {
        return 0; // CRCï¿½ï¿½ï¿½ï¿½
    }

    uint8_t func_code = request[1];
    uint8_t response_len = 0;

    switch (func_code)
    {
    case 0x03:
    { // ï¿½ï¿½ï¿½ï¿½ï¿½Ö¼Ä´ï¿½ï¿½ï¿½
        uint16_t start_addr = (request[2] << 8) | request[3];
        uint16_t reg_count = (request[4] << 8) | request[5];

        // ï¿½ï¿½ï¿½ï¿½Ö·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
        if (reg_count == 0 || reg_count > 2 || start_addr + reg_count > 2)
        {
            response[0] = modbus_slave_address;
            response[1] = 0x83;
            response[2] = 0x02;
            return 3;
        }

        response[0] = modbus_slave_address;
        response[1] = 0x03;
        response[2] = reg_count * 2;
        response_len = 3;

        for (uint16_t i = 0; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = 0;

            switch (reg_addr)
            {
            case REG_SYS_CONTROL:
                reg_value = sys_data.system_control;
                break;
            case REG_SYS_REQUEST_POWER:
                reg_value = sys_data.request_power;
                break;
            }

            response[response_len++] = (reg_value >> 8) & 0xFF;
            response[response_len++] = reg_value & 0xFF;
        }
        break;
    }

    case 0x04:
    { // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ä´ï¿½ï¿½ï¿?
        uint16_t start_addr = (request[2] << 8) | request[3];
        uint16_t reg_count = (request[4] << 8) | request[5];
        DiagnosticInfo diagnosticInfo = {0U};
        StateMachineOutput stateOutput = {0U};

        // ï¿½ï¿½ï¿½ï¿½Ö·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
        if ((reg_count == 0U) ||
            (reg_count > MODBUS_MAX_READ_INPUT_REGS) ||
            (start_addr >= MODBUS_INPUT_REGISTER_COUNT) ||
            (reg_count > (MODBUS_INPUT_REGISTER_COUNT - start_addr)))
        {
            /* ÇëÇó³¬³öÒÑ¶¨ÒåÊäÈë¼Ä´æÆ÷±íÊ±·µ»Ø·Ç·¨µØÖ·£¬±ÜÃâÇ°¶ËÎó¶ÁÎ´¶¨ÒåÄÚ´æ¡£ */
            response[0] = modbus_slave_address;
            response[1] = 0x84;
            response[2] = 0x02;
            return 3;
        }

        /* ½øÈë×é°üÇ°Ö»²É¼¯Ò»´Î¿ìÕÕ£¬±£Ö¤Í¬Ò»Ö¡ÀïµÄÕï¶Ï×Ö¶ÎÀ´×ÔÍ¬Ò»¸öÊ±¿Ì¡£ */
        DiagnosticGetInfo(&diagnosticInfo);
        StateMachineGetOutput(&stateOutput);

        response[0] = modbus_slave_address;
        response[1] = 0x04;
        response[2] = (uint8_t)(reg_count * 2U);
        response_len = 3;

        for (uint16_t i = 0; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = get_input_register_value(reg_addr, &diagnosticInfo, &stateOutput);

            response[response_len++] = (reg_value >> 8) & 0xFF;
            response[response_len++] = reg_value & 0xFF;
        }
        break;
    }

    case 0x10:
    { // Ð´ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö¼Ä´ï¿½ï¿½ï¿½
        uint16_t reg_addr = (request[2] << 8) | request[3];
        uint16_t reg_value = (request[4] << 8) | request[5];

        // ï¿½ï¿½ï¿½Ä´ï¿½ï¿½ï¿½ï¿½ï¿½Ö·
        if (reg_addr > 5)
        {
            response[0] = modbus_slave_address;
            response[1] = 0x90;
            response[2] = 0x02;
            return 3;
        }

        // Ð´ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
        uint8_t write_success = 0;
        switch (reg_addr)
        {
        case REG_SYS_CONTROL:
            if (reg_value == 0x55 || reg_value == 0xAA ||
                reg_value == 0xCC || reg_value == 0x66)
            {
                sys_data.system_control = reg_value;
                execute_system_command((SystemCommand)reg_value);
                write_success = 1;
            }
            break;

        case REG_SYS_REQUEST_POWER:
            if (reg_value <= 3000)
            {
                sys_data.request_power = reg_value;
                write_success = 1;
            }
            break;

        /*ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½*/
        case REG_INLET_VALVE_CONTRL:
            if (reg_value)
            {
                HSD_H2in_ctrl_ENABLE;
            }
            else
            {
                HSD_H2in_ctrl_DISABLE;
            }
            write_success = 1;
            break;
        case REG_EXHAUST_VALVE_CONTRL:
            if (reg_value)
            {
                HSD_H2out_ctrl_ENABLE;
            }
            else
            {
                HSD_H2out_ctrl_DISABLE;
            }
            write_success = 1;
            break;
        case REG_FAN_CONTRL:
            sys_data.fan_ctrl = (100 - reg_value);
            PWM_SETState(PWM_FAN_ctrl1, 25000, reg_value, 1);
            write_success = 1;
            break;
        case REG_DCDC_CONTRL:
            sys_data.dcdc_ctrl = reg_value;
            DCDC_Test_Contrl_Flag = 1;
            write_success = 1;
            break;
        }

        if (!write_success)
        {
            response[0] = modbus_slave_address;
            response[1] = 0x90;
            response[2] = 0x03;
            return 3;
        }

        // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ó¦
        response[0] = modbus_slave_address;
        response[1] = 0x10;
        response[2] = request[2];
        response[3] = request[3];
        response[4] = request[4];
        response[5] = request[5];
        response_len = 6;
        break;
    }

    default: // ï¿½ï¿½Ö§ï¿½ÖµÄ¹ï¿½ï¿½ï¿½ï¿½ï¿½
        response[0] = modbus_slave_address;
        response[1] = func_code | 0x80;
        response[2] = 0x01;
        response_len = 3;
        break;
    }

    return response_len;
}

/**
 * @brief  ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ModbusÖ¡ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ñ­ï¿½ï¿½ï¿½Ðµï¿½ï¿½Ã£ï¿½
 * @retval ï¿½ï¿½
 */
void HyBMS_Simple_Callback(void)
{
    if (!modbus_frame_ready)
    {
        return;
    }

    uint8_t response[MODBUS_TX_BUFFER_SIZE];
    uint8_t response_len = 0;

    // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
    response_len = process_modbus_request(received_frame.buffer, received_frame.length, response);

    // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ó¦ï¿½ï¿½ï¿½ï¿½ï¿½ï¿?
    if (response_len > 0)
    {
        // ï¿½ï¿½ï¿½ã²¢ï¿½ï¿½ï¿½CRC
        uint16_t crc = modbus_crc16(response, response_len);
        response[response_len++] = crc & 0xFF;
        response[response_len++] = (crc >> 8) & 0xFF;

        // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ó¦
        RS485_SendResponse_IT(response, response_len);
    }

    // ï¿½ï¿½ï¿½ï¿½ï¿½Ö?
    modbus_frame_ready = 0;
}
