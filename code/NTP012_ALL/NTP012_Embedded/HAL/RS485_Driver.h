#ifndef __RS485_DRIVER_H
#define __RS485_DRIVER_H

/**
 * @file RS485_Driver.h
 * @brief 声明 RS485 方向控制和中断发送接口。
 *
 * 本文件只描述 485 方向脚、发送忙状态和发送完成/错误处理入口。
 * 接收 DMA 环形缓冲不放在这里，已由 serial_rx_dma.c 管理；Modbus 协议解析
 * 不放在这里，已由 ModbusRTU_handle.c 管理。
 */

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>
#include <stdbool.h>
#include "usart.h"
#include "tim.h"
#include "sys_config.h"

/* RS485 发送缓存长度：响应数据先拷贝到静态缓存，等待 UART 中断发送完成。 */
#define RS485_TX_BUFFER_SIZE 256U

/* 切换 RS485 收发器到接收方向。 */
void RS485_DE_RE_RESET(void);

/* 切换 RS485 收发器到发送方向。 */
void RS485_DE_RE_SET(void);

/* 启动 RS485 中断发送；data 可为栈上响应，函数内部会先拷贝到静态缓存。 */
HAL_StatusTypeDef RS485_SendResponse_IT(uint8_t *data, uint8_t length);

/* UART 发送完成后调用，用于清发送忙并切回接收方向。 */
void RS485_HandleTxComplete(UART_HandleTypeDef *huart);

/* UART 错误恢复时调用，用于清发送忙并切回接收方向。 */
void RS485_HandleUartError(UART_HandleTypeDef *huart);

/* 查询当前 RS485 是否仍有响应帧处于发送中。 */
uint8_t RS485_IsTxBusy(void);

#ifdef __cplusplus
}
#endif

#endif
