/**
 * @file serial_uart_callbacks.c
 * @brief 承接 UART HAL 回调并转发给串口传输模块。
 *
 * 本文件对外实现 HAL_UARTEx_RxEventCallback()、HAL_UART_TxCpltCallback()
 * 和 HAL_UART_ErrorCallback() 三个 HAL 弱回调覆盖函数。典型调用关系：
 * USART1 ReceiveToIdle DMA 产生接收事件后进入 HAL_UARTEx_RxEventCallback()，
 * 再转发给 serial_rx_dma.c 搬运 DMA 新增字节；UART 中断发送完成后进入
 * HAL_UART_TxCpltCallback()，再转发给 RS485_Driver.c 切回接收方向；
 * UART 错误回调进入 HAL_UART_ErrorCallback()，再交给 serial_rx_dma.c
 * 清理半帧、恢复 485 方向并重启 DMA 接收。
 */

#include "dcConfig.h"
#include "RS485_Driver.h"
#include "serial_rx_dma.h"

#if (MOUDLE_TEST_ENABLE == 1)

/**
 * @brief UART ReceiveToIdle DMA 回调入口。
 * @param huart HAL UART 句柄。
 * @param Size HAL 给出的 DMA 当前写入位置。
 * @return 无。
 * @note 这里只做回调转发，具体环形 DMA 区间处理放在 serial_rx_dma.c。
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    /* UART 接收回调只转发，不在中断上下文里解析 Modbus 或访问寄存器表。 */
    SerialRxDma_HandleRxEvent(huart, Size);
}

/**
 * @brief UART 发送完成回调入口。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note USART1 发送完成后由 RS485 驱动切回接收方向，避免总线长期保持发送。
 */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    /* 发送完成后必须尽快释放 485 总线，具体方向脚处理放在 RS485 驱动。 */
    RS485_HandleTxComplete(huart);
}

/**
 * @brief UART 错误回调入口。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note 错误恢复细节放在 serial_rx_dma.c，避免回调文件继续堆接收状态变量。
 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    /* UART 错误可能留下半帧或发送忙状态，统一交给接收 DMA 层恢复。 */
    SerialRxDma_HandleUartError(huart);
}

#endif /* MOUDLE_TEST_ENABLE == 1 */
