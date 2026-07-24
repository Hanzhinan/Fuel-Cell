/**
 * @file boot_modbus.c
 * @brief 实现 Bootloader 485 自定义升级协议的组帧、CRC16 校验和响应发送。
 *
 * 本文件只处理 0x41 升级功能码。Bootloader 主循环调用 BootModbusTask()，
 * 本模块收到完整帧后调用 UpgradeBegin()、UpgradeWrite()、UpgradeEnd()、
 * UpgradeAbort() 或 UpgradeStatus()，不直接操作业务寄存器和系统状态机。
 */

#include "boot_modbus.h"

#include <string.h>

#include "boot_upgrade.h"

/* Bootloader 485 从站地址：第一版固定为 0x01，与当前 UI 默认地址一致。 */
#define BOOT_MODBUS_SLAVE_ADDR 0x01U

/* Bootloader 升级帧最大长度：地址、功能码、子命令、offset、长度、128 字节数据和 CRC。 */
#define BOOT_MODBUS_RX_BUFFER_SIZE 160U

/* Bootloader 升级响应最大长度：状态、进度、大小等字段加 CRC。 */
#define BOOT_MODBUS_TX_BUFFER_SIZE 32U

/* Modbus CRC16 初始值。 */
#define BOOT_MODBUS_CRC_INIT 0xFFFFU

/* Modbus CRC16 低位优先多项式。 */
#define BOOT_MODBUS_CRC_POLY 0xA001U

/* 升级短帧长度：地址、功能码、子命令、CRC_LO、CRC_HI。 */
#define BOOT_MODBUS_SHORT_FRAME_LEN 5U

/* 升级开始帧长度：短帧基础上增加 size/crc32/version 三个 u32。 */
#define BOOT_MODBUS_BEGIN_FRAME_LEN 17U

/* 升级数据帧头长度：地址、功能码、子命令、offset u32、dataLen。 */
#define BOOT_MODBUS_DATA_HEADER_LEN 8U

/* 升级数据帧固定开销：数据帧头加 CRC16。 */
#define BOOT_MODBUS_DATA_FIXED_LEN 10U

/* 帧地址字段下标。 */
#define BOOT_MODBUS_ADDR_INDEX 0U

/* 帧功能码字段下标。 */
#define BOOT_MODBUS_FUNC_INDEX 1U

/* 帧子命令字段下标。 */
#define BOOT_MODBUS_SUBCMD_INDEX 2U

/* 数据区第一个字节下标。 */
#define BOOT_MODBUS_PAYLOAD_INDEX 3U

/* 数据帧长度字段下标。 */
#define BOOT_MODBUS_DATA_LEN_INDEX 7U

/* 数据帧 bin 数据起始下标。 */
#define BOOT_MODBUS_DATA_INDEX 8U

/* 响应状态码：非法命令，不映射 BootError，表示帧格式或子命令不支持。 */
#define BOOT_MODBUS_STATUS_BAD_CMD 0x80U

/* UART 最后一位发送完成等待超时：避免硬件异常时 Bootloader 卡死在方向切换前。 */
#define BOOT_MODBUS_TC_WAIT_MS 20U

/* 32 位字段字节数：用于解析 size、CRC32、version、offset。 */
#define BOOT_MODBUS_U32_BYTES 4U

/* 485 方向脚所在 GPIO：Bootloader 不依赖 App 的 RS485_Driver。 */
#define BOOT_RS485_DIR_GPIO GPIOA

/* 485 方向脚：PA11，高电平发送，低电平接收。 */
#define BOOT_RS485_DIR_PIN GPIO_PIN_11

/* 当前使用的 UART 句柄：由 BootModbusInit() 绑定。 */
static UART_HandleTypeDef *gBootUart = NULL;

/* Bootloader 485 接收缓存：轮询字节先进入这里，完整帧再解析。 */
static uint8_t gRxBuffer[BOOT_MODBUS_RX_BUFFER_SIZE] = {0U};

/* Bootloader 485 接收缓存写入位置。 */
static uint16_t gRxIndex = 0U;

/* 最近一次收到 485 字节的 tick，用于启动等待窗口判断。 */
static uint32_t gLastRxTick = 0U;

/**
 * @brief 计算 Modbus RTU CRC16。
 * @param data 待计算数据指针，不能为空。
 * @param length 待计算长度，不包含末尾 CRC。
 * @return CRC16 结果，低字节先发送。
 * @note Bootloader 和 App 使用同一 RTU CRC 算法，便于 UI/网关复用。
 */
static uint16_t BootModbusCrc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = BOOT_MODBUS_CRC_INIT;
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
                crc = (uint16_t)((crc >> 1U) ^ BOOT_MODBUS_CRC_POLY);
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return crc;
}

/**
 * @brief 按大端读取 32 位字段。
 * @param data 字段起始指针，不能为空。
 * @return 解析后的 32 位无符号值。
 * @note 升级协议固定大端，便于在 CAN/485/网关之间统一查看十六进制数据。
 */
static uint32_t BootReadU32Be(const uint8_t *data)
{
    if (data == NULL)
    {
        return 0U;
    }

    return (((uint32_t)data[0] << 24U) |
            ((uint32_t)data[1] << 16U) |
            ((uint32_t)data[2] << 8U) |
            (uint32_t)data[3]);
}

/**
 * @brief 按大端写入 32 位字段。
 * @param data 输出指针，不能为空。
 * @param value 待写入数值。
 * @return 无。
 * @note 响应里的 offset/size 使用大端，方便 PC 工具直接解析。
 */
static void BootWriteU32Be(uint8_t *data, uint32_t value)
{
    if (data == NULL)
    {
        return;
    }

    data[0] = (uint8_t)((value >> 24U) & 0xFFU);
    data[1] = (uint8_t)((value >> 16U) & 0xFFU);
    data[2] = (uint8_t)((value >> 8U) & 0xFFU);
    data[3] = (uint8_t)(value & 0xFFU);
}

/**
 * @brief 清空当前接收缓存。
 * @param 无。
 * @return 无。
 * @note 地址错误、长度异常或已处理完整帧后调用，避免残留字节污染下一帧。
 */
static void BootModbusResetRx(void)
{
    gRxIndex = 0U;
    (void)memset(gRxBuffer, 0, sizeof(gRxBuffer));
}

/**
 * @brief 判断当前接收缓存是否形成完整升级帧。
 * @param buffer 接收缓存指针，不能为空。
 * @param length 当前接收长度。
 * @return true 表示完整，false 表示继续等待。
 * @note 只支持 0x41 升级功能码，其他功能码直接丢弃，避免 Bootloader 误处理业务帧。
 */
static bool BootModbusIsFrameReady(const uint8_t *buffer, uint16_t length)
{
    uint8_t subcmd;
    uint8_t dataLen;

    if (buffer == NULL)
    {
        return false;
    }

    if (length < BOOT_MODBUS_SHORT_FRAME_LEN)
    {
        return false;
    }

    if ((buffer[BOOT_MODBUS_ADDR_INDEX] != BOOT_MODBUS_SLAVE_ADDR) ||
        (buffer[BOOT_MODBUS_FUNC_INDEX] != BOOT_MODBUS_FUNC_UPGRADE))
    {
        /* Bootloader 阶段不响应普通业务帧，避免升级等待期干扰旧 UI 轮询。 */
        BootModbusResetRx();
        return false;
    }

    subcmd = buffer[BOOT_MODBUS_SUBCMD_INDEX];
    switch (subcmd)
    {
    case BOOT_UPGRADE_SUBCMD_BEGIN:
        return (length >= BOOT_MODBUS_BEGIN_FRAME_LEN);

    case BOOT_UPGRADE_SUBCMD_DATA:
        if (length < BOOT_MODBUS_DATA_HEADER_LEN)
        {
            return false;
        }
        dataLen = buffer[BOOT_MODBUS_DATA_LEN_INDEX];
        return (length >= (uint16_t)(BOOT_MODBUS_DATA_FIXED_LEN + dataLen));

    case BOOT_UPGRADE_SUBCMD_END:
    case BOOT_UPGRADE_SUBCMD_QUERY:
    case BOOT_UPGRADE_SUBCMD_ABORT:
        return (length >= BOOT_MODBUS_SHORT_FRAME_LEN);

    default:
        return true;
    }
}

/**
 * @brief 发送升级响应帧。
 * @param subcmd 当前响应对应的子命令。
 * @param status 0 表示成功，非 0 表示错误码。
 * @return 无。
 * @note 响应统一返回 state/error/offset/size，方便 UI/网关显示进度。
 */
static void BootModbusSendResponse(uint8_t subcmd, uint8_t status)
{
    uint8_t txBuffer[BOOT_MODBUS_TX_BUFFER_SIZE] = {0U};
    uint16_t crc;
    uint16_t txLen = 0U;
    uint32_t waitStart;
    BootUpgradeInfo info;

    if (gBootUart == NULL)
    {
        return;
    }

    (void)memset(&info, 0, sizeof(info));
    UpgradeStatus(&info);

    txBuffer[txLen++] = BOOT_MODBUS_SLAVE_ADDR;
    txBuffer[txLen++] = BOOT_MODBUS_FUNC_UPGRADE;
    txBuffer[txLen++] = subcmd;
    txBuffer[txLen++] = status;
    txBuffer[txLen++] = (uint8_t)(info.state & 0xFFU);
    txBuffer[txLen++] = (uint8_t)(info.error & 0xFFU);
    BootWriteU32Be(&txBuffer[txLen], info.writeOffset);
    txLen = (uint16_t)(txLen + BOOT_MODBUS_U32_BYTES);
    BootWriteU32Be(&txBuffer[txLen], info.appSize);
    txLen = (uint16_t)(txLen + BOOT_MODBUS_U32_BYTES);

    crc = BootModbusCrc16(txBuffer, txLen);
    txBuffer[txLen++] = (uint8_t)(crc & 0xFFU);
    txBuffer[txLen++] = (uint8_t)((crc >> 8U) & 0xFFU);

    /* 发送前切 485 方向，发送完成后等 TC 再切回接收，避免尾字节被截断。 */
    HAL_GPIO_WritePin(BOOT_RS485_DIR_GPIO, BOOT_RS485_DIR_PIN, GPIO_PIN_SET);
    (void)HAL_UART_Transmit(gBootUart, txBuffer, txLen, 100U);
    waitStart = HAL_GetTick();
    while ((__HAL_UART_GET_FLAG(gBootUart, UART_FLAG_TC) == RESET) &&
           ((HAL_GetTick() - waitStart) < BOOT_MODBUS_TC_WAIT_MS))
    {
        /* 等待最后一位真正推出 485 总线；超时后仍切回接收，避免 485 总线长期被占用。 */
    }
    HAL_GPIO_WritePin(BOOT_RS485_DIR_GPIO, BOOT_RS485_DIR_PIN, GPIO_PIN_RESET);
}

/**
 * @brief 处理一帧已完成升级请求。
 * @param frame 请求帧指针，不能为空。
 * @param length 请求帧长度。
 * @return 无。
 * @note CRC 错误静默丢弃；格式错误返回 BAD_CMD，Flash/CRC 错误返回 BootError。
 */
static void BootModbusHandleFrame(const uint8_t *frame, uint16_t length)
{
    uint16_t calcCrc;
    uint16_t recvCrc;
    uint8_t subcmd;
    BootError error = kBootErrorNone;

    if ((frame == NULL) || (length < BOOT_MODBUS_SHORT_FRAME_LEN))
    {
        return;
    }

    calcCrc = BootModbusCrc16(frame, (uint16_t)(length - 2U));
    recvCrc = (uint16_t)(((uint16_t)frame[length - 1U] << 8U) | frame[length - 2U]);
    if (calcCrc != recvCrc)
    {
        /* CRC 错误说明串口帧已损坏，升级协议按 RTU 习惯静默丢弃。 */
        return;
    }

    subcmd = frame[BOOT_MODBUS_SUBCMD_INDEX];
    switch (subcmd)
    {
    case BOOT_UPGRADE_SUBCMD_BEGIN:
        if (length != BOOT_MODBUS_BEGIN_FRAME_LEN)
        {
            BootModbusSendResponse(subcmd, BOOT_MODBUS_STATUS_BAD_CMD);
            return;
        }
        error = UpgradeBegin(BootReadU32Be(&frame[BOOT_MODBUS_PAYLOAD_INDEX]),
                             BootReadU32Be(&frame[BOOT_MODBUS_PAYLOAD_INDEX + BOOT_MODBUS_U32_BYTES]),
                             BootReadU32Be(&frame[BOOT_MODBUS_PAYLOAD_INDEX + (2U * BOOT_MODBUS_U32_BYTES)]));
        BootModbusSendResponse(subcmd, (uint8_t)error);
        break;

    case BOOT_UPGRADE_SUBCMD_DATA:
    {
        uint8_t dataLen = frame[BOOT_MODBUS_DATA_LEN_INDEX];
        uint16_t expectLen = (uint16_t)(BOOT_MODBUS_DATA_FIXED_LEN + dataLen);

        if ((length != expectLen) || (dataLen == 0U) || (dataLen > BOOT_UPGRADE_MAX_DATA_BYTES))
        {
            BootModbusSendResponse(subcmd, BOOT_MODBUS_STATUS_BAD_CMD);
            return;
        }

        error = UpgradeWrite(BootReadU32Be(&frame[BOOT_MODBUS_PAYLOAD_INDEX]),
                             &frame[BOOT_MODBUS_DATA_INDEX],
                             dataLen);
        BootModbusSendResponse(subcmd, (uint8_t)error);
        break;
    }

    case BOOT_UPGRADE_SUBCMD_END:
        if (length != BOOT_MODBUS_SHORT_FRAME_LEN)
        {
            BootModbusSendResponse(subcmd, BOOT_MODBUS_STATUS_BAD_CMD);
            return;
        }
        error = UpgradeEnd();
        BootModbusSendResponse(subcmd, (uint8_t)error);
        break;

    case BOOT_UPGRADE_SUBCMD_QUERY:
        if (length != BOOT_MODBUS_SHORT_FRAME_LEN)
        {
            BootModbusSendResponse(subcmd, BOOT_MODBUS_STATUS_BAD_CMD);
            return;
        }
        BootModbusSendResponse(subcmd, (uint8_t)kBootErrorNone);
        break;

    case BOOT_UPGRADE_SUBCMD_ABORT:
        if (length != BOOT_MODBUS_SHORT_FRAME_LEN)
        {
            BootModbusSendResponse(subcmd, BOOT_MODBUS_STATUS_BAD_CMD);
            return;
        }
        error = UpgradeAbort();
        BootModbusSendResponse(subcmd, (uint8_t)error);
        break;

    default:
        BootModbusSendResponse(subcmd, BOOT_MODBUS_STATUS_BAD_CMD);
        break;
    }
}

/**
 * @brief 初始化 Bootloader 485 升级协议层。
 * @param huart USART1 句柄指针，不能为空。
 * @return 无。
 * @note 本函数不初始化硬件，只保存句柄并清空协议缓存。
 */
void BootModbusInit(UART_HandleTypeDef *huart)
{
    gBootUart = huart;
    gLastRxTick = HAL_GetTick();
    BootModbusResetRx();
}

/**
 * @brief Bootloader 主循环中的 485 升级协议任务。
 * @param 无。
 * @return 无。
 * @note 使用 0 超时轮询 UART，避免阻塞 Bootloader 跳转 App 的等待窗口。
 */
void BootModbusTask(void)
{
    uint8_t byte;

    if (gBootUart == NULL)
    {
        return;
    }

    while (HAL_UART_Receive(gBootUart, &byte, 1U, 0U) == HAL_OK)
    {
        gLastRxTick = HAL_GetTick();

        if (gRxIndex >= BOOT_MODBUS_RX_BUFFER_SIZE)
        {
            /* 超过最大升级帧长度说明主机帧异常，清空后等待下一帧。 */
            BootModbusResetRx();
        }

        gRxBuffer[gRxIndex++] = byte;
        if (BootModbusIsFrameReady(gRxBuffer, gRxIndex) != false)
        {
            BootModbusHandleFrame(gRxBuffer, gRxIndex);
            BootModbusResetRx();
        }
    }
}

/**
 * @brief 读取最近一次收到 485 字节的系统 tick。
 * @param 无。
 * @return HAL tick，单位 ms。
 * @note Bootloader 主循环用该值判断升级主机是否仍在通信。
 */
uint32_t BootModbusLastTick(void)
{
    return gLastRxTick;
}
