#ifndef SERIAL_RX_DMA_H
#define SERIAL_RX_DMA_H

/**
 * @file serial_rx_dma.h
 * @brief 声明串口 DMA + IDLE 接收搬运接口。
 *
 * 本文件只负责把 UART DMA 环形缓冲中的新增字节搬运给上层协议解析器。
 * 当前实现先服务 USART1/RS485/Modbus；后续增加 4G 串口时，可在保持接口
 * 思路不变的前提下扩展通道，不需要把 DMA 接收逻辑塞进 Modbus 或 RS485 发送层。
 */

#include <stdint.h>

#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 处理 UART ReceiveToIdle DMA 回调，按新增区间把字节交给上层协议。 */
void SerialRxDma_HandleRxEvent(UART_HandleTypeDef *huart, uint16_t receivedSize);

/* 处理 UART 错误回调，复位接收位置、清空协议组帧缓存并重启 DMA 接收。 */
void SerialRxDma_HandleUartError(UART_HandleTypeDef *huart);

/* 复位当前串口 DMA 接收状态，通常用于错误恢复或协议重同步。 */
void SerialRxDma_Reset(void);

#ifdef __cplusplus
}
#endif

#endif /* SERIAL_RX_DMA_H */
