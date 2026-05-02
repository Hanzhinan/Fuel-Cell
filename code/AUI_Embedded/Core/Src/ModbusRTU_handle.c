#include "ModbusRTU_handle.h"
#include "dcConfig.h"
#include "DCDC_TEST_Driver.h"

/* 全局变量定义 */
volatile uint8_t modbus_frame_ready = 0;
SystemData sys_data;
uint8_t modbus_slave_address = 0x01;
extern uint16_t FAN_Duty_Data;
uint8_t DCDC_Test_Contrl_Flag = 0;

/* 私有变量 */
static uint8_t rx_buffer[MODBUS_RX_BUFFER_SIZE];
static uint16_t rx_index = 0;
static ModbusFrame received_frame;

/**
 * @brief  复位接收缓冲区
 * @retval 无
 */
void Modbus_Reset_Rx_Buffer(void)
{
    rx_index = 0;
    memset(rx_buffer, 0, MODBUS_RX_BUFFER_SIZE);
}

/**
 * @brief  初始化Modbus RTU
 * @param  slave_address: 本机从站地址
 * @retval 无
 */
void ModbusRTU_Simple_Init(uint8_t slave_address)
{
    modbus_slave_address = slave_address;
    Modbus_Reset_Rx_Buffer();
    modbus_frame_ready = 0;

    // 初始化系统数据
    memset(&sys_data, 0, sizeof(SystemData));
    sys_data.system_status = STATUS_INIT;
    sys_data.fault_level = FAULT_NONE;
    sys_data.system_control = 0x0000;
    sys_data.request_power = 0;
}

/**
 * @brief  CRC16计算（接收完整帧后计算）
 * @param  data: 数据缓冲区
 * @param  length: 数据长度
 * @retval CRC16值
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
 * @brief  检查帧是否完整
 * @param  buffer: 接收缓冲区
 * @param  length: 已接收长度
 * @retval 1:完整帧，0:不完整
 */
uint8_t check_frame_complete(uint8_t *buffer, uint16_t length)
{
    // 最小帧长检查
    if (length < MODBUS_MIN_FRAME_LEN)
    {
        return 0;
    }

    // 检查地址是否匹配（非必需，但可以提前过滤）
    if (buffer[0] != modbus_slave_address && buffer[0] != 0xFF)
    {
        // 不是发给本机的帧，可以重置缓冲区
        Modbus_Reset_Rx_Buffer();
        return 0; // 返回完整，但会在处理时丢弃
    }

    // 对于固定长度的功能码，检查是否达到预期长度
    uint8_t func_code = buffer[1];

    // 根据功能码判断期望长度
    switch (func_code)
    {
    case 0x03: // 读保持寄存器
    case 0x04: // 读输入寄存器
    case 0x10: // 写单个保持寄存器
        // 固定8字节：地址1+功能码1+数据4+CRC2
        return (length >= 8);

    default:
        // 不支持的功能码，无法判断长度
        // 可以返回完整，然后在处理时返回异常响应
        return 1;
    }
}

/**
 * @brief  处理接收到的字节（在UART中断中调用）
 * @param  byte: 接收到的字节
 * @retval 无
 */
void SerialProtocol_Simple_ProcessByte(uint8_t byte)
{
    // 如果缓冲区已满，则重置
    if (rx_index >= MODBUS_RX_BUFFER_SIZE)
    {
        Modbus_Reset_Rx_Buffer();
    }

    // 存储字节
    rx_buffer[rx_index++] = byte;

    // 检查是否收到完整帧
    if (check_frame_complete(rx_buffer, rx_index))
    {
        // 复制到接收帧结构
        memcpy(received_frame.buffer, rx_buffer, rx_index);
        received_frame.length = rx_index;
        received_frame.slave_address = rx_buffer[0];
        received_frame.function_code = rx_buffer[1];

        // 设置帧就绪标志
        modbus_frame_ready = 1;

        // 重置接收缓冲区，准备接收下一帧
        Modbus_Reset_Rx_Buffer();
    }
}

/**
 * @brief  执行系统控制命令
 * @param  cmd: 控制命令
 * @retval 无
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

/**
 * @brief  获取输入寄存器值
 * @param  reg_addr: 寄存器地址
 * @retval 寄存器值
 */
static uint16_t get_input_register_value(uint16_t reg_addr)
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
        value = 0;
        break;
    }

    return value;
}

/**
 * @brief  更新系统数据（输入寄存器）
 * @retval 无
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
 * @brief  处理Modbus请求
 * @param  request: 请求帧缓冲区
 * @param  req_len: 请求帧长度
 * @param  response: 响应缓冲区
 * @retval 响应数据长度（不含CRC）
 */
uint8_t process_modbus_request(uint8_t *request, uint16_t req_len, uint8_t *response)
{
    // 检查地址
    if (request[0] != modbus_slave_address && request[0] != 0xFF)
    {
        return 0; // 不是发给本机的帧
    }

    // 检查CRC
    if (req_len < 2)
    {
        return 0; // 帧太短
    }

    uint16_t crc_calc = modbus_crc16(request, req_len - 2);
    uint16_t crc_received = (request[req_len - 1] << 8) | request[req_len - 2];

    if (crc_calc != crc_received)
    {
        return 0; // CRC错误
    }

    uint8_t func_code = request[1];
    uint8_t response_len = 0;

    switch (func_code)
    {
    case 0x03:
    { // 读保持寄存器
        uint16_t start_addr = (request[2] << 8) | request[3];
        uint16_t reg_count = (request[4] << 8) | request[5];

        // 检查地址和数量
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
    { // 读输入寄存器
        uint16_t start_addr = (request[2] << 8) | request[3];
        uint16_t reg_count = (request[4] << 8) | request[5];

        // 检查地址和数量
        if (reg_count == 0 || reg_count > 15 || start_addr + reg_count > 15)
        {
            response[0] = modbus_slave_address;
            response[1] = 0x84;
            response[2] = 0x02;
            return 3;
        }

        response[0] = modbus_slave_address;
        response[1] = 0x04;
        response[2] = reg_count * 2;
        response_len = 3;

        for (uint16_t i = 0; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = get_input_register_value(reg_addr);

            response[response_len++] = (reg_value >> 8) & 0xFF;
            response[response_len++] = reg_value & 0xFF;
        }
        break;
    }

    case 0x10:
    { // 写单个保持寄存器
        uint16_t reg_addr = (request[2] << 8) | request[3];
        uint16_t reg_value = (request[4] << 8) | request[5];

        // 检查寄存器地址
        if (reg_addr > 5)
        {
            response[0] = modbus_slave_address;
            response[1] = 0x90;
            response[2] = 0x02;
            return 3;
        }

        // 写入数据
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

        /*测试用例*/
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

        // 回显响应
        response[0] = modbus_slave_address;
        response[1] = 0x10;
        response[2] = request[2];
        response[3] = request[3];
        response[4] = request[4];
        response[5] = request[5];
        response_len = 6;
        break;
    }

    default: // 不支持的功能码
        response[0] = modbus_slave_address;
        response[1] = func_code | 0x80;
        response[2] = 0x01;
        response_len = 3;
        break;
    }

    return response_len;
}

/**
 * @brief  处理完整的Modbus帧（在主循环中调用）
 * @retval 无
 */
void HyBMS_Simple_Callback(void)
{
    if (!modbus_frame_ready)
    {
        return;
    }

    uint8_t response[MODBUS_TX_BUFFER_SIZE];
    uint8_t response_len = 0;

    // 处理请求
    response_len = process_modbus_request(received_frame.buffer, received_frame.length, response);

    // 如果生成了响应，发送
    if (response_len > 0)
    {
        // 计算并添加CRC
        uint16_t crc = modbus_crc16(response, response_len);
        response[response_len++] = crc & 0xFF;
        response[response_len++] = (crc >> 8) & 0xFF;

        // 发送响应
        RS485_SendResponse_IT(response, response_len);
    }

    // 清除标志
    modbus_frame_ready = 0;
}
