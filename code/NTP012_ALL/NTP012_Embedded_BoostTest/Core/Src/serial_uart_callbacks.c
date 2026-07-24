/**
 * @file serial_uart_callbacks.c
 * @brief UART HAL 回调转发层。
 *
 * 本文件只负责把 HAL 的 UART 回调转发给串口 DMA 接收层和 RS485 驱动层，
 * 不在中断回调内解析 Modbus，不在中断回调内修改控制状态机。
 *
 * 对外入口：
 * 1. HAL_UARTEx_RxEventCallback()：ReceiveToIdle DMA 接收事件入口。
 * 2. HAL_UART_TxCpltCallback()：发送完成事件入口。
 * 3. HAL_UART_ErrorCallback()：串口错误恢复入口。
 *
 * 调用关系：
 * HAL 回调 -> 本文件 -> serial_rx_dma.c / RS485_Driver.c。
 */

#include "dcConfig.h"
#include "RS485_Driver.h"
#include "serial_rx_dma.h"

/**
 * @brief UART ReceiveToIdle DMA 回调入口。
 * @param huart HAL UART 句柄。
 * @param Size HAL 给出的 DMA 当前写入位置。
 * @return 无。
 * @note 中断里只转发事件，协议解析放在主循环，避免影响控制时序。
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    /* 只做接收事件转发，环形缓冲处理在 serial_rx_dma.c。 */
    SerialRxDma_HandleRxEvent(huart, Size);
}

/**
 * @brief UART 发送完成回调入口。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note RS485 半双工发送结束后必须及时切回接收方向，避免下一帧丢失。
 */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    /* 统一由 RS485 驱动处理方向脚切换。 */
    RS485_HandleTxComplete(huart);
}

/**
 * @brief UART 错误回调入口。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note 统一清理半帧并重启 ReceiveToIdle DMA，避免残留脏数据。
 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    /* 错误恢复逻辑在 serial_rx_dma.c，避免回调层堆积状态变量。 */
    SerialRxDma_HandleUartError(huart);
}
