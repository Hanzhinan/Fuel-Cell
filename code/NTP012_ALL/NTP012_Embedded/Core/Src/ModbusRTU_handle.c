/**
 * @file ModbusRTU_handle.c
 * @brief 实现 Modbus RTU 帧解析、CRC 校验、功能码分发和 RS485 响应发送。
 *
 * 典型调用关系：ModbusRTU_Simple_Init() 初始化从站上下文；串口接收路径逐字节调用
 * SerialProtocol_Simple_ProcessByte() 组帧；主循环调用 HyBMS_Simple_Callback() 处理
 * 已完成帧并回复。寄存器地址、读写校验和 UI 字段映射已拆到 modbus_registers.c，
 * 本文件不直接处理具体寄存器业务含义。
 */
#include "ModbusRTU_handle.h"
#include <stddef.h>
#include <string.h>

#include "control_diagnostic.h"
#include "control_state_machine.h"
#include "RS485_Driver.h"
#include "boot_shared.h"

/* Modbus RTU 核心：当前用于 USART1 RS485 从站通信。 */

/* Modbus 广播地址：当前仅用于兼容旧逻辑，响应仍按本机地址返回。 */
#define MODBUS_BROADCAST_ADDRESS 0xFFU

/* Modbus 功能码：读保持寄存器。 */
#define MODBUS_FUNC_READ_HOLDING_REGS 0x03U

/* Modbus 功能码：读输入寄存器。 */
#define MODBUS_FUNC_READ_INPUT_REGS 0x04U

/* Modbus 功能码：写多个保持寄存器。 */
#define MODBUS_FUNC_WRITE_MULTIPLE_REGS 0x10U

/* 自定义升级功能码：App 侧只处理进入 Bootloader 命令。 */
#define MODBUS_FUNC_UPGRADE BOOT_MODBUS_FUNC_UPGRADE

/* Modbus 异常码偏移：异常响应功能码等于原功能码或 0x80。 */
#define MODBUS_EXCEPTION_FUNC_OFFSET 0x80U

/* Modbus 异常码：非法功能。 */
#define MODBUS_EXCEPTION_ILLEGAL_FUNC 0x01U

/* Modbus 异常码：非法地址或非法数量。 */
#define MODBUS_EXCEPTION_ILLEGAL_ADDR 0x02U

/* Modbus 异常码：非法寄存器数值。 */
#define MODBUS_EXCEPTION_ILLEGAL_VALUE 0x03U

/* Modbus CRC 初始值：RTU CRC16 标准要求从 0xFFFF 开始。 */
#define MODBUS_CRC_INIT_VALUE 0xFFFFU

/* Modbus CRC 多项式：RTU CRC16 低位在前算法使用 0xA001。 */
#define MODBUS_CRC_POLY_VALUE 0xA001U

/* 16 位寄存器高低字节拆分掩码。 */
#define MODBUS_BYTE_MASK 0xFFU

/* Modbus 帧地址字段下标：用于统一解析请求帧地址。 */
#define MODBUS_FRAME_ADDR_INDEX 0U

/* Modbus 帧功能码字段下标：用于统一解析请求帧功能码。 */
#define MODBUS_FRAME_FUNC_INDEX 1U

/* Modbus 帧起始地址高字节下标。 */
#define MODBUS_FRAME_START_ADDR_HI_INDEX 2U

/* Modbus 帧起始地址低字节下标。 */
#define MODBUS_FRAME_START_ADDR_LO_INDEX 3U

/* Modbus 帧寄存器数量高字节下标。 */
#define MODBUS_FRAME_REG_COUNT_HI_INDEX 4U

/* Modbus 帧寄存器数量低字节下标。 */
#define MODBUS_FRAME_REG_COUNT_LO_INDEX 5U

/* 0x10 写多个寄存器请求中的数据字节数字段下标。 */
#define MODBUS_FRAME_BYTE_COUNT_INDEX 6U

/* 0x10 写多个寄存器请求中第一个寄存器高字节下标。 */
#define MODBUS_FRAME_WRITE_DATA_INDEX 7U

/* 单个 Modbus 寄存器占用字节数。 */
#define MODBUS_REGISTER_BYTE_LEN 2U

/* Modbus 请求中地址和功能码的最小长度。 */
#define MODBUS_ADDR_FUNC_LEN 2U

/* Modbus 异常响应长度：地址、异常功能码、异常码。 */
#define MODBUS_EXCEPTION_RESPONSE_LEN 3U

/* Modbus 正常读响应头长度：地址、功能码、字节数。 */
#define MODBUS_READ_RESPONSE_HEADER_LEN 3U

/* Modbus 读响应总开销：响应头 3 字节加 CRC 2 字节。 */
#define MODBUS_READ_RESPONSE_OVERHEAD_LEN 5U

/* Modbus 0x10 正常 ACK 长度：地址、功能码、起始地址、寄存器数量。 */
#define MODBUS_WRITE_MULTIPLE_ACK_LEN 6U

/* 读寄存器请求固定长度：地址、功能码、起始地址、数量、CRC。 */
#define MODBUS_READ_REQUEST_LEN 8U

/* 写多个寄存器最小请求长度：地址、功能码、起始地址、数量、字节数和 CRC。 */
#define MODBUS_WRITE_MULTIPLE_MIN_LEN 9U

/* 写多个寄存器数据前缀长度：地址到 byte count 共 7 字节。 */
#define MODBUS_WRITE_MULTIPLE_HEADER_LEN 7U

/* 写多个寄存器完整帧额外长度：数据前缀 7 字节加 CRC 2 字节。 */
#define MODBUS_WRITE_MULTIPLE_FIXED_LEN 9U

/* App 进入 Bootloader 请求长度：地址、功能码、子命令和 CRC。 */
#define MODBUS_UPGRADE_SHORT_FRAME_LEN 5U

/* 升级开始帧长度：App 不执行升级，但需要完整丢弃，避免剩余字节污染下一帧。 */
#define MODBUS_UPGRADE_BEGIN_FRAME_LEN 17U

/* 升级数据帧头长度：地址、功能码、子命令、offset u32、dataLen。 */
#define MODBUS_UPGRADE_DATA_HEADER_LEN 8U

/* 升级数据帧固定开销：数据帧头加 CRC。 */
#define MODBUS_UPGRADE_DATA_FIXED_LEN 10U

/* 升级数据帧长度字段下标。 */
#define MODBUS_UPGRADE_DATA_LEN_INDEX 7U

/* App 进入升级后延时复位时间：确保 ACK 有机会完整发出。 */
#define MODBUS_BOOT_RESET_DELAY_MS 200U

/* 升级响应无 CRC 长度：地址、功能码、子命令、状态、state/error、offset、size。 */
#define MODBUS_UPGRADE_RESPONSE_LEN 14U

/* 升级响应状态码：不支持的升级子命令。 */
#define MODBUS_UPGRADE_STATUS_BAD_CMD 0x80U

/* 升级开始子命令：App 侧只完整接收并拒绝，真正处理在 Bootloader。 */
#define MODBUS_UPGRADE_SUBCMD_BEGIN 0x01U

/* 升级数据子命令：App 侧只完整接收并拒绝，真正处理在 Bootloader。 */
#define MODBUS_UPGRADE_SUBCMD_DATA 0x02U

/* 升级结束子命令：App 侧只完整接收并拒绝，真正处理在 Bootloader。 */
#define MODBUS_UPGRADE_SUBCMD_END 0x03U

/* 升级查询子命令：App 侧只完整接收并拒绝，真正处理在 Bootloader。 */
#define MODBUS_UPGRADE_SUBCMD_QUERY 0x04U

/* 升级取消子命令：App 侧只完整接收并拒绝，真正处理在 Bootloader。 */
#define MODBUS_UPGRADE_SUBCMD_ABORT 0x05U

/* 完整帧就绪标志：接收路径置位，主循环处理后清零。 */
volatile uint8_t modbus_frame_ready = 0U;

/* Modbus 从站地址：默认 0x01，初始化时可由调用方覆盖。 */
uint8_t modbus_slave_address = 0x01U;

/* 临时接收缓存：串口字节流先在这里组完整 RTU 帧。 */
static uint8_t rx_buffer[MODBUS_RX_BUFFER_SIZE] = {0U};

/* 临时接收缓存写入下标：防止错误帧残留影响下一帧解析。 */
static uint16_t rx_index = 0U;

/* 当前已完成请求帧：主循环处理该快照，避免接收路径直接解析协议。 */
static ModbusFrame received_frame = {0U};

/* 待补发响应缓存：当 RS485 发送忙时保留上一帧响应。 */
static uint8_t pending_response_buffer[MODBUS_TX_BUFFER_SIZE] = {0U};

/* 待补发响应长度：非 0 表示主循环下次优先重试发送。 */
static uint8_t pending_response_length = 0U;

/* 进入 Bootloader 复位挂起标志：ACK 发完后再复位，避免主机收不到确认帧。 */
static uint8_t gBootResetPending = 0U;

/* 进入 Bootloader 请求时刻：用于 ACK 后延时复位。 */
static uint32_t gBootResetTickMs = 0U;

/**
 * @brief 清空临时接收组帧缓存。
 * @param 无。
 * @return 无。
 * @note 错误地址、缓存满或完整帧已转存后调用，防止残留字节污染下一帧。
 */
void Modbus_Reset_Rx_Buffer(void)
{
    rx_index = 0U;
    (void)memset(rx_buffer, 0, sizeof(rx_buffer));
}

/**
 * @brief 兼容旧串口协议的复位函数名。
 * @param 无。
 * @return 无。
 * @note 旧私有串口协议已删除；这里保留同名入口只清空当前 Modbus RTU
 *       接收组帧缓存，避免旧 main.o 或旧调用点在链接阶段缺符号，同时不恢复旧 ECU 协议解析。
 */
void SerialProtocol_Reset(void)
{
    /* 当前通信链路只使用 Modbus RTU，因此旧复位名直接转发到新的接收缓存复位函数。 */
    Modbus_Reset_Rx_Buffer();
}

/**
 * @brief 初始化 Modbus 从站上下文和寄存器缓存。
 * @param slave_address 本机 Modbus 从站地址。
 * @return 无。
 * @note 在 USART1/RS485 初始化后调用一次；寄存器缓存初始化委托给 modbus_registers.c。
 */
void ModbusRTU_Simple_Init(uint8_t slave_address)
{
    modbus_slave_address = slave_address;
    Modbus_Reset_Rx_Buffer();
    modbus_frame_ready = 0U;
    pending_response_length = 0U;
    (void)memset(pending_response_buffer, 0, sizeof(pending_response_buffer));
    ModbusRegisters_Init();
}

/**
 * @brief 计算 Modbus RTU CRC16。
 * @param data 待计算数据指针，不包含末尾 CRC。
 * @param length 待计算数据长度。
 * @return CRC16 结果；data 为空时返回 0。
 * @note 低字节先发送，调用方负责把返回值拆成 CRC_LO/CRC_HI。
 */
static uint16_t ModbusCalculateCrc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = MODBUS_CRC_INIT_VALUE;
    uint16_t index;
    uint8_t bitIndex;

    if (data == NULL)
    {
        return 0U;
    }

    for (index = 0U; index < length; index++)
    {
        crc ^= (uint16_t)data[index];
        for (bitIndex = 0U; bitIndex < 8U; bitIndex++)
        {
            if ((crc & 0x0001U) != 0U)
            {
                crc >>= 1;
                crc ^= MODBUS_CRC_POLY_VALUE;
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
 * @brief 按大端写入 32 位字段。
 * @param data 输出缓存指针，不能为空。
 * @param value 待写入的 32 位数值。
 * @return 无。
 * @note 升级响应固定大端，便于 UI/网关和 Bootloader 使用同一套解析方式。
 */
static void ModbusWriteU32Be(uint8_t *data, uint32_t value)
{
    if (data == NULL)
    {
        return;
    }

    data[0] = (uint8_t)((value >> 24U) & MODBUS_BYTE_MASK);
    data[1] = (uint8_t)((value >> 16U) & MODBUS_BYTE_MASK);
    data[2] = (uint8_t)((value >> 8U) & MODBUS_BYTE_MASK);
    data[3] = (uint8_t)(value & MODBUS_BYTE_MASK);
}

/**
 * @brief 生成 App 阶段升级命令响应。
 * @param subcmd 升级子命令。
 * @param status 响应状态，0 表示成功。
 * @param state BootState 状态。
 * @param error BootError 错误码。
 * @param response 响应缓存指针，不能为空。
 * @return 不含 CRC 的响应长度。
 * @note App 阶段不接收 bin 数据，offset/size 固定返回 0。
 */
static uint8_t ModbusBuildUpgradeResponse(uint8_t subcmd,
                                          uint8_t status,
                                          uint8_t state,
                                          uint8_t error,
                                          uint8_t *response)
{
    uint8_t responseLen = 0U;

    if (response == NULL)
    {
        return 0U;
    }

    response[responseLen++] = modbus_slave_address;
    response[responseLen++] = MODBUS_FUNC_UPGRADE;
    response[responseLen++] = subcmd;
    response[responseLen++] = status;
    response[responseLen++] = state;
    response[responseLen++] = error;
    ModbusWriteU32Be(&response[responseLen], 0U);
    responseLen = (uint8_t)(responseLen + 4U);
    ModbusWriteU32Be(&response[responseLen], 0U);
    responseLen = (uint8_t)(responseLen + 4U);

    return responseLen;
}

/**
 * @brief 处理 App 阶段的自定义升级命令。
 * @param request 请求帧指针，包含 CRC。
 * @param req_len 请求帧长度。
 * @param response 响应缓存指针，返回时不包含 CRC。
 * @return 响应长度；0 表示无需响应。
 * @note App 只接受进入 Bootloader 子命令，其余升级命令必须复位进 Bootloader 后再发送。
 */
static uint8_t ModbusProcessUpgradeRequest(const uint8_t *request, uint16_t req_len, uint8_t *response)
{
    uint8_t subcmd;
    uint8_t status = MODBUS_UPGRADE_STATUS_BAD_CMD;
    uint8_t state = (uint8_t)kBootStateIdle;
    uint8_t error = (uint8_t)kBootErrorNone;

    if ((request == NULL) || (response == NULL) || (req_len < MODBUS_UPGRADE_SHORT_FRAME_LEN))
    {
        return 0U;
    }

    subcmd = request[2];
    if ((subcmd == BOOT_UPGRADE_SUBCMD_ENTER) && (req_len == MODBUS_UPGRADE_SHORT_FRAME_LEN))
    {
        if (BootFlagWriteForceUpgrade() != false)
        {
            /* 先回 ACK，再由主循环等待发送完成后复位，避免主站误判进入升级失败。 */
            status = (uint8_t)kBootErrorNone;
            state = (uint8_t)kBootStateForceUpgrade;
            gBootResetPending = 1U;
            gBootResetTickMs = HAL_GetTick();
        }
        else
        {
            status = (uint8_t)kBootErrorFlash;
            error = (uint8_t)kBootErrorFlash;
        }
    }

    return ModbusBuildUpgradeResponse(subcmd, status, state, error, response);
}

/**
 * @brief 判断当前接收缓存是否已经形成完整 Modbus RTU 帧。
 * @param buffer 接收缓存指针。
 * @param length 当前缓存长度。
 * @return 1 表示已经完整，0 表示仍需继续接收。
 * @note 非本机地址会清空缓存重新同步，避免后续字节被误拼成合法帧。
 */
static uint8_t ModbusIsFrameComplete(const uint8_t *buffer, uint16_t length)
{
    if (buffer == NULL)
    {
        return 0U;
    }

    if (length < MODBUS_MIN_FRAME_LEN)
    {
        return 0U;
    }

    if ((buffer[MODBUS_FRAME_ADDR_INDEX] != modbus_slave_address) &&
        (buffer[MODBUS_FRAME_ADDR_INDEX] != MODBUS_BROADCAST_ADDRESS))
    {
        Modbus_Reset_Rx_Buffer();
        return 0U;
    }

    switch (buffer[MODBUS_FRAME_FUNC_INDEX])
    {
    case MODBUS_FUNC_READ_HOLDING_REGS:
    case MODBUS_FUNC_READ_INPUT_REGS:
        return (length >= MODBUS_READ_REQUEST_LEN) ? 1U : 0U;

    case MODBUS_FUNC_WRITE_MULTIPLE_REGS:
        if (length < MODBUS_WRITE_MULTIPLE_HEADER_LEN)
        {
            return 0U;
        }
        return (length >= (uint16_t)(MODBUS_WRITE_MULTIPLE_FIXED_LEN + buffer[MODBUS_FRAME_BYTE_COUNT_INDEX])) ? 1U : 0U;

    case MODBUS_FUNC_UPGRADE:
        if (length < (MODBUS_FRAME_FUNC_INDEX + 2U))
        {
            return 0U;
        }

        switch (buffer[2])
        {
        case BOOT_UPGRADE_SUBCMD_ENTER:
            return (length >= MODBUS_UPGRADE_SHORT_FRAME_LEN) ? 1U : 0U;

        case MODBUS_UPGRADE_SUBCMD_BEGIN:
            return (length >= MODBUS_UPGRADE_BEGIN_FRAME_LEN) ? 1U : 0U;

        case MODBUS_UPGRADE_SUBCMD_DATA:
            if (length < MODBUS_UPGRADE_DATA_HEADER_LEN)
            {
                return 0U;
            }
            return (length >= (uint16_t)(MODBUS_UPGRADE_DATA_FIXED_LEN + buffer[MODBUS_UPGRADE_DATA_LEN_INDEX])) ? 1U : 0U;

        case MODBUS_UPGRADE_SUBCMD_END:
        case MODBUS_UPGRADE_SUBCMD_QUERY:
        case MODBUS_UPGRADE_SUBCMD_ABORT:
            return (length >= MODBUS_UPGRADE_SHORT_FRAME_LEN) ? 1U : 0U;

        default:
            return (length >= MODBUS_UPGRADE_SHORT_FRAME_LEN) ? 1U : 0U;
        }

    default:
        /* 未支持功能码也需要尽快形成异常响应，避免接收缓存一直等待。 */
        return 1U;
    }
}

/**
 * @brief 串口接收路径逐字节调用的 Modbus 组帧入口。
 * @param byte 新收到的一个串口字节。
 * @return 无。
 * @note DMA/IDLE 层只负责搬运字节，完整帧解析和响应发送由主循环完成。
 */
void SerialProtocol_Simple_ProcessByte(uint8_t byte)
{
    if (rx_index >= MODBUS_RX_BUFFER_SIZE)
    {
        /* 缓存满说明当前帧异常，清空后重新同步下一帧。 */
        Modbus_Reset_Rx_Buffer();
    }

    rx_buffer[rx_index++] = byte;

    if (ModbusIsFrameComplete(rx_buffer, rx_index) != 0U)
    {
        if ((modbus_frame_ready == 0U) && (pending_response_length == 0U))
        {
            /* 收到完整帧后转存快照，避免主循环处理时接收缓存被继续写入。 */
            (void)memcpy(received_frame.buffer, rx_buffer, rx_index);
            received_frame.length = rx_index;
            received_frame.slave_address = rx_buffer[MODBUS_FRAME_ADDR_INDEX];
            received_frame.function_code = rx_buffer[MODBUS_FRAME_FUNC_INDEX];
            modbus_frame_ready = 1U;
        }

        Modbus_Reset_Rx_Buffer();
    }
}

/**
 * @brief 解析一帧 Modbus 请求并生成不含 CRC 的响应。
 * @param request 请求帧指针，包含地址、功能码、数据和 CRC。
 * @param req_len 请求帧长度。
 * @param response 响应缓存指针，返回时不包含 CRC。
 * @return 响应长度；0 表示无需响应或请求无效。
 * @note 非法地址/数量返回异常码 0x02，非法数值返回异常码 0x03。
 */
static uint8_t ModbusProcessRequest(const uint8_t *request, uint16_t req_len, uint8_t *response)
{
    if ((request == NULL) || (response == NULL))
    {
        /* 入参异常说明调用链有问题，不能继续访问请求或响应缓冲区。 */
        return 0U;
    }

    if (req_len < MODBUS_ADDR_FUNC_LEN)
    {
        /* 至少需要地址和功能码，长度不足时不能判断 CRC 或生成异常响应。 */
        return 0U;
    }

    if ((request[MODBUS_FRAME_ADDR_INDEX] != modbus_slave_address) &&
        (request[MODBUS_FRAME_ADDR_INDEX] != MODBUS_BROADCAST_ADDRESS))
    {
        /* 非本机地址直接丢弃，不响应，避免多从站总线冲突。 */
        return 0U;
    }

    uint16_t crc_calc = ModbusCalculateCrc16(request, (uint16_t)(req_len - MODBUS_REGISTER_BYTE_LEN));
    uint16_t crc_received = (uint16_t)((request[req_len - 1U] << 8U) | request[req_len - 2U]);

    if (crc_calc != crc_received)
    {
        /* CRC 错误说明链路帧损坏，按 Modbus RTU 习惯静默丢弃。 */
        return 0U;
    }

    uint8_t func_code = request[MODBUS_FRAME_FUNC_INDEX];
    uint8_t response_len = 0U;

    switch (func_code)
    {
    case MODBUS_FUNC_UPGRADE:
        response_len = ModbusProcessUpgradeRequest(request, req_len, response);
        break;

    case MODBUS_FUNC_READ_HOLDING_REGS:
    {
        uint16_t start_addr = (uint16_t)((request[MODBUS_FRAME_START_ADDR_HI_INDEX] << 8U) |
                                         request[MODBUS_FRAME_START_ADDR_LO_INDEX]);
        uint16_t reg_count = (uint16_t)((request[MODBUS_FRAME_REG_COUNT_HI_INDEX] << 8U) |
                                        request[MODBUS_FRAME_REG_COUNT_LO_INDEX]);

        if ((reg_count == 0U) ||
            ((((uint32_t)reg_count) * MODBUS_REGISTER_BYTE_LEN) + MODBUS_READ_RESPONSE_OVERHEAD_LEN >
            MODBUS_TX_BUFFER_SIZE) ||
            ((ModbusRegisters_IsControlHoldingRange(start_addr, reg_count) == 0U) &&
             (ModbusRegisters_IsUiInjectHoldingRange(start_addr, reg_count) == 0U) &&
             (ModbusRegisters_IsParamHoldingRange(start_addr, reg_count) == 0U)))
        {
            response[0] = modbus_slave_address;
            response[1] = (uint8_t)(MODBUS_FUNC_READ_HOLDING_REGS | MODBUS_EXCEPTION_FUNC_OFFSET);
            response[2] = MODBUS_EXCEPTION_ILLEGAL_ADDR;
            return MODBUS_EXCEPTION_RESPONSE_LEN;
        }

        response[0] = modbus_slave_address;
        response[1] = MODBUS_FUNC_READ_HOLDING_REGS;
        response[2] = (uint8_t)(reg_count * MODBUS_REGISTER_BYTE_LEN);
        response_len = MODBUS_READ_RESPONSE_HEADER_LEN;

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = ModbusRegisters_GetHoldingValue(reg_addr);

            response[response_len++] = (uint8_t)((reg_value >> 8U) & MODBUS_BYTE_MASK);
            response[response_len++] = (uint8_t)(reg_value & MODBUS_BYTE_MASK);
        }
        break;
    }

    case MODBUS_FUNC_READ_INPUT_REGS:
    {
        uint16_t start_addr = (uint16_t)((request[MODBUS_FRAME_START_ADDR_HI_INDEX] << 8U) |
                                         request[MODBUS_FRAME_START_ADDR_LO_INDEX]);
        uint16_t reg_count = (uint16_t)((request[MODBUS_FRAME_REG_COUNT_HI_INDEX] << 8U) |
                                        request[MODBUS_FRAME_REG_COUNT_LO_INDEX]);
        DiagnosticInfo diagnosticInfo = {0U};
        StateMachineOutput stateOutput = {0U};

        if ((reg_count == 0U) ||
            (reg_count > MODBUS_MAX_READ_INPUT_REGS) ||
            (start_addr >= MODBUS_INPUT_REGISTER_COUNT) ||
            (reg_count > (MODBUS_INPUT_REGISTER_COUNT - start_addr)))
        {
            /* 读输入寄存器只能访问 UI 快照表，越界统一返回非法地址/数量。 */
            response[0] = modbus_slave_address;
            response[1] = (uint8_t)(MODBUS_FUNC_READ_INPUT_REGS | MODBUS_EXCEPTION_FUNC_OFFSET);
            response[2] = MODBUS_EXCEPTION_ILLEGAL_ADDR;
            return MODBUS_EXCEPTION_RESPONSE_LEN;
        }

        /* 每次响应前抓取诊断和状态机快照，保证同一帧内字段来自同一轮状态。 */
        DiagnosticGetInfo(&diagnosticInfo);
        StateMachineGetOutput(&stateOutput);

        response[0] = modbus_slave_address;
        response[1] = MODBUS_FUNC_READ_INPUT_REGS;
        response[2] = (uint8_t)(reg_count * MODBUS_REGISTER_BYTE_LEN);
        response_len = MODBUS_READ_RESPONSE_HEADER_LEN;

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            uint16_t reg_addr = start_addr + i;
            uint16_t reg_value = ModbusRegisters_GetUiValue(reg_addr, &diagnosticInfo, &stateOutput);

            response[response_len++] = (uint8_t)((reg_value >> 8U) & MODBUS_BYTE_MASK);
            response[response_len++] = (uint8_t)(reg_value & MODBUS_BYTE_MASK);
        }
        break;
    }

    case MODBUS_FUNC_WRITE_MULTIPLE_REGS:
    {
        uint16_t start_addr = (uint16_t)((request[MODBUS_FRAME_START_ADDR_HI_INDEX] << 8U) |
                                         request[MODBUS_FRAME_START_ADDR_LO_INDEX]);
        uint16_t reg_count = (uint16_t)((request[MODBUS_FRAME_REG_COUNT_HI_INDEX] << 8U) |
                                        request[MODBUS_FRAME_REG_COUNT_LO_INDEX]);
        uint8_t byte_count = request[MODBUS_FRAME_BYTE_COUNT_INDEX];
        uint16_t reg_values[MODBUS_MAX_WRITE_HOLDING_REGS] = {0U};
        uint8_t write_success = 1U;
        uint8_t sync_ui_inject_before_write = 0U;

        if ((req_len < MODBUS_WRITE_MULTIPLE_MIN_LEN) ||
            (reg_count == 0U) ||
            (reg_count > MODBUS_MAX_WRITE_HOLDING_REGS) ||
            (byte_count != (uint8_t)(reg_count * MODBUS_REGISTER_BYTE_LEN)) ||
            (req_len != (uint16_t)(MODBUS_WRITE_MULTIPLE_FIXED_LEN + byte_count)) ||
            ((ModbusRegisters_IsControlHoldingRange(start_addr, reg_count) == 0U) &&
             (ModbusRegisters_IsUiInjectHoldingRange(start_addr, reg_count) == 0U) &&
             (ModbusRegisters_IsParamHoldingRange(start_addr, reg_count) == 0U)))
        {
            /* 地址、数量、字节数或帧长不匹配时，按非法地址/数量响应。 */
            response[0] = modbus_slave_address;
            response[1] = (uint8_t)(MODBUS_FUNC_WRITE_MULTIPLE_REGS | MODBUS_EXCEPTION_FUNC_OFFSET);
            response[2] = MODBUS_EXCEPTION_ILLEGAL_ADDR;
            return MODBUS_EXCEPTION_RESPONSE_LEN;
        }

        for (uint16_t i = 0U; i < reg_count; i++)
        {
            uint16_t value_offset = (uint16_t)(MODBUS_FRAME_WRITE_DATA_INDEX +
                                               (i * MODBUS_REGISTER_BYTE_LEN));
            reg_values[i] = (uint16_t)((request[value_offset] << 8U) |
                                       request[(uint16_t)(value_offset + 1U)]);
            if (ModbusRegisters_ValidateHoldingValue((uint16_t)(start_addr + i), reg_values[i]) == 0U)
            {
                /* 数值非法要先停止整帧写入，避免一部分寄存器已经生效。 */
                write_success = 0U;
            }

            if (ModbusRegisters_ShouldSyncUiInject((uint16_t)(start_addr + i), reg_values[i]) != 0U)
            {
                sync_ui_inject_before_write = 1U;
            }

            if (write_success == 0U)
            {
                break;
            }
        }

        if ((write_success != 0U) &&
            (ModbusRegisters_ValidateHoldingFrame(start_addr, reg_count, reg_values) == 0U))
        {
            /* 整帧校验用于排气整表等跨寄存器参数，失败时整帧不生效。 */
            write_success = 0U;
        }

        if (write_success == 0U)
        {
            response[0] = modbus_slave_address;
            response[1] = (uint8_t)(MODBUS_FUNC_WRITE_MULTIPLE_REGS | MODBUS_EXCEPTION_FUNC_OFFSET);
            response[2] = MODBUS_EXCEPTION_ILLEGAL_VALUE;
            return MODBUS_EXCEPTION_RESPONSE_LEN;
        }

        if (sync_ui_inject_before_write != 0U)
        {
            /* 首次打开 UI 注入前先复制实时值，避免未写字段被默认 0 覆盖。 */
            ModbusRegisters_SyncUiInject();
        }

        ModbusRegisters_SetHoldingFrame(start_addr, reg_count, reg_values);

        /* 整帧寄存器全部写完后再提交 DCDC 目标，避免同一帧内电压/电流分两次生效。 */
        ModbusRegisters_CommitDcdcTargetsIfTouched(start_addr, reg_count);

        response[0] = modbus_slave_address;
        response[1] = MODBUS_FUNC_WRITE_MULTIPLE_REGS;
        response[2] = request[MODBUS_FRAME_START_ADDR_HI_INDEX];
        response[3] = request[MODBUS_FRAME_START_ADDR_LO_INDEX];
        response[4] = request[MODBUS_FRAME_REG_COUNT_HI_INDEX];
        response[5] = request[MODBUS_FRAME_REG_COUNT_LO_INDEX];
        response_len = MODBUS_WRITE_MULTIPLE_ACK_LEN;
        break;
    }

    default:
        /* 不支持的功能码按 Modbus 异常响应，不进入寄存器层。 */
        response[0] = modbus_slave_address;
        response[1] = (uint8_t)(func_code | MODBUS_EXCEPTION_FUNC_OFFSET);
        response[2] = MODBUS_EXCEPTION_ILLEGAL_FUNC;
        response_len = MODBUS_EXCEPTION_RESPONSE_LEN;
        break;
    }

    return response_len;
}

/**
 * @brief 主循环中的 Modbus 处理入口。
 * @param 无。
 * @return 无。
 * @note 若上一帧因 RS485 发送忙被暂存，则优先补发；否则处理新完成的请求帧。
 */
void HyBMS_Simple_Callback(void)
{
    HAL_StatusTypeDef tx_status;

    if ((gBootResetPending != 0U) &&
        (pending_response_length == 0U) &&
        ((HAL_GetTick() - gBootResetTickMs) >= MODBUS_BOOT_RESET_DELAY_MS))
    {
        /*
         * 进入升级 ACK 已经启动发送，200ms 足够当前短响应发送完成。
         * 这里不再依赖 RS485 发送忙标志，避免发送完成回调时序异常导致一直留在 App，
         * 上位机随后发 QUERY 时收到 App 的 0x80 BAD_CMD。
         */
        NVIC_SystemReset();
    }

    if (pending_response_length > 0U)
    {
        /* 上一轮发送忙时缓存了完整响应，本轮先补发，避免丢掉主站请求结果。 */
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

    /* 先解析并生成不带 CRC 的响应，CRC 统一在发送前追加。 */
    response_len = ModbusProcessRequest(received_frame.buffer, received_frame.length, response);

    if (response_len > 0U)
    {
        uint16_t crc = ModbusCalculateCrc16(response, response_len);
        response[response_len++] = (uint8_t)(crc & MODBUS_BYTE_MASK);
        response[response_len++] = (uint8_t)((crc >> 8U) & MODBUS_BYTE_MASK);

        tx_status = RS485_SendResponse_IT(response, response_len);
        if (tx_status != HAL_OK)
        {
            /* 发送忙时暂存响应，下轮主循环优先重试，避免直接丢帧。 */
            (void)memcpy(pending_response_buffer, response, response_len);
            pending_response_length = response_len;
        }
    }

    /* 当前请求已经处理完成，即使 CRC 错误无响应，也要释放帧就绪标志。 */
    modbus_frame_ready = 0U;
}
