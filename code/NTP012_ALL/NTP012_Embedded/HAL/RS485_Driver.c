/**
 * @file RS485_Driver.c
 * @brief 实现 RS485 方向脚控制和 UART 中断发送。
 *
 * 本文件对外提供 RS485_DE_RE_RESET()、RS485_DE_RE_SET()、
 * RS485_SendResponse_IT()、RS485_HandleTxComplete()、RS485_HandleUartError()
 * 和 RS485_IsTxBusy()。ModbusRTU_handle.c 生成响应帧后调用发送接口；
 * HAL_UART_TxCpltCallback() 调用发送完成入口切回接收方向。接收 DMA 环形缓冲
 * 不放在本文件，避免 485 传输方向控制和串口接收搬运继续混在一起。
 */

#include "RS485_Driver.h"

#include <string.h>

/* RS485 静态发送缓存：Modbus 响应常在栈上生成，中断发送完成前必须先拷贝。 */
static uint8_t g_rs485TxBuffer[RS485_TX_BUFFER_SIZE] = {0U};

/* RS485 发送忙标志：防止上一帧未发完时覆盖静态发送缓存。 */
static volatile uint8_t g_rs485TxBusy = 0U;

/**
 * @brief 切换 RS485 收发器到接收方向。
 * @param 无。
 * @return 无。
 * @note 发送完成或错误恢复后必须调用，避免长期占用 485 总线。
 */
void RS485_DE_RE_RESET(void)
{
    HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_RESET);
}

/**
 * @brief 切换 RS485 收发器到发送方向。
 * @param 无。
 * @return 无。
 * @note 启动 UART 发送前调用，确保收发器驱动总线输出。
 */
void RS485_DE_RE_SET(void)
{
    HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_SET);
}

/**
 * @brief 查询 RS485 当前是否处于发送忙状态。
 * @param 无。
 * @return 1 表示发送中，0 表示空闲。
 * @note Modbus 主循环可据此决定是否暂存响应并稍后重试。
 */
uint8_t RS485_IsTxBusy(void)
{
    return g_rs485TxBusy;
}

/**
 * @brief 启动 RS485 UART 中断发送。
 * @param data 待发送数据指针，函数内部会复制到静态缓存。
 * @param length 待发送字节数，必须大于 0 且不超过 RS485_TX_BUFFER_SIZE。
 * @return HAL_OK 表示已启动发送；HAL_BUSY 表示上一帧未完成；HAL_ERROR 表示参数或 HAL 发送失败。
 * @note 本函数只负责发送和方向控制，不解析 Modbus，也不处理接收 DMA。
 */
HAL_StatusTypeDef RS485_SendResponse_IT(uint8_t *data, uint8_t length)
{
    HAL_StatusTypeDef status;

    if ((data == NULL) || (length == 0U))
    {
        return HAL_ERROR;
    }

    if (length > RS485_TX_BUFFER_SIZE)
    {
        return HAL_ERROR;
    }

    if (g_rs485TxBusy != 0U)
    {
        return HAL_BUSY;
    }

    /* 先拷贝到静态缓存，避免调用方栈上 response 在中断发送完成前失效。 */
    (void)memcpy(g_rs485TxBuffer, data, length);

    /* 发送前切到发送方向，并置忙保护静态缓存。 */
    RS485_DE_RE_SET();
    g_rs485TxBusy = 1U;

    status = HAL_UART_Transmit_IT(&huart1, g_rs485TxBuffer, length);
    if (status != HAL_OK)
    {
        /* HAL 未成功启动发送时立即恢复空闲和接收方向，避免总线被占住。 */
        g_rs485TxBusy = 0U;
        RS485_DE_RE_RESET();
    }

    return status;
}

/**
 * @brief UART 发送完成后的 RS485 收尾处理。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note 仅处理 USART1；发送完成后清忙并切回接收方向。
 */
void RS485_HandleTxComplete(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    g_rs485TxBusy = 0U;
    RS485_DE_RE_RESET();
}

/**
 * @brief UART 错误时的 RS485 发送状态恢复。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note 仅清理 485 方向和发送忙；DMA 接收重启由 serial_rx_dma.c 负责。
 */
void RS485_HandleUartError(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    g_rs485TxBusy = 0U;
    RS485_DE_RE_RESET();
}
