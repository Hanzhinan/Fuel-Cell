/**
 * @file serial_rx_dma.c
 * @brief 实现 UART DMA + IDLE 接收搬运逻辑。
 *
 * 本文件对外提供 SerialRxDma_HandleRxEvent()、SerialRxDma_HandleUartError()
 * 和 SerialRxDma_Reset()。HAL 的 HAL_UARTEx_RxEventCallback() 调用
 * SerialRxDma_HandleRxEvent()，本文件根据 DMA 当前写入位置和上次处理位置计算
 * 新增字节区间，再逐字节交给 Modbus 组帧入口。UART 错误回调调用
 * SerialRxDma_HandleUartError()，该函数清理接收状态并重启 USART1 DMA 接收。
 */

#include "serial_rx_dma.h"

#include "ModbusRTU_handle.h"
#include "RS485_Driver.h"
#include "usart.h"

/* USART1 DMA 上次已处理位置：用于从环形 DMA 缓冲中找出新增字节区间。 */
static uint16_t gUsart1RxDmaLastPos = 0U;

/**
 * @brief 处理 USART1 DMA 环形缓冲中的一个连续区间。
 * @param startPos 起始下标，包含该位置。
 * @param endPos 结束下标，不包含该位置。
 * @return 无。
 * @note 上层 Modbus 仍沿用逐字节组帧接口，避免本次拆分同时改协议解析逻辑。
 */
static void SerialRxDma_ProcessUsart1Range(uint16_t startPos, uint16_t endPos)
{
    uint16_t index;

    if ((startPos >= USART1_RX_DMA_BUFFER_SIZE) ||
        (endPos > USART1_RX_DMA_BUFFER_SIZE) ||
        (startPos >= endPos))
    {
        /* 区间非法说明回调参数异常，直接丢弃本段，避免数组越界。 */
        return;
    }

    for (index = startPos; index < endPos; index++)
    {
        /* 保留 uartRxData 旧调试变量，同时把字节交给 Modbus 组帧。 */
        uartRxData = usart1RxDmaBuffer[index];
        SerialProtocol_Simple_ProcessByte(uartRxData);
    }
}

/**
 * @brief 复位当前串口 DMA 接收状态。
 * @param 无。
 * @return 无。
 * @note 目前只管理 USART1；后续扩展 4G 串口时再增加独立通道状态。
 */
void SerialRxDma_Reset(void)
{
    gUsart1RxDmaLastPos = 0U;
}

/**
 * @brief 处理 UART ReceiveToIdle DMA 回调。
 * @param huart HAL UART 句柄。
 * @param receivedSize HAL 回调给出的 DMA 当前写入位置。
 * @return 无。
 * @note 仅处理 USART1；DMA 环形回绕时先处理尾部，再处理头部。
 */
void SerialRxDma_HandleRxEvent(UART_HandleTypeDef *huart, uint16_t receivedSize)
{
    uint16_t currentPos;

    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    currentPos = receivedSize;
    if (currentPos > USART1_RX_DMA_BUFFER_SIZE)
    {
        /* HAL 正常不会给出越界位置，这里钳位防止数组访问越界。 */
        currentPos = USART1_RX_DMA_BUFFER_SIZE;
    }

    if (currentPos == gUsart1RxDmaLastPos)
    {
        /* IDLE 可能重复触发但没有新字节，直接返回避免重复喂给 Modbus。 */
        return;
    }

    if (currentPos > gUsart1RxDmaLastPos)
    {
        /* DMA 未回绕，直接处理上次位置到当前位置之间的新增字节。 */
        SerialRxDma_ProcessUsart1Range(gUsart1RxDmaLastPos, currentPos);
    }
    else
    {
        /* DMA 环形缓冲已回绕，必须先处理尾部，再处理头部，保持字节顺序。 */
        SerialRxDma_ProcessUsart1Range(gUsart1RxDmaLastPos, USART1_RX_DMA_BUFFER_SIZE);
        SerialRxDma_ProcessUsart1Range(0U, currentPos);
    }

    gUsart1RxDmaLastPos = currentPos;
}

/**
 * @brief 处理 UART 错误回调并重启 USART1 DMA 接收。
 * @param huart HAL UART 句柄。
 * @return 无。
 * @note 错误恢复时同时清理 RS485 发送忙状态和 Modbus 组帧缓存，避免半帧残留。
 */
void SerialRxDma_HandleUartError(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    /* UART 错误可能打断发送或接收，先让 RS485 回到接收方向。 */
    RS485_HandleUartError(huart);

    /* 清 UART 错误标志并清协议半帧，保证下一帧从干净状态重新接收。 */
    __HAL_UART_CLEAR_PEFLAG(huart);
    huart->ErrorCode = HAL_UART_ERROR_NONE;
    SerialRxDma_Reset();
    Modbus_Reset_Rx_Buffer();

    /* DMA 先停再启，避免 HAL 内部仍处于 busy 状态导致后续 IDLE 回调不再触发。 */
    (void)HAL_UART_DMAStop(huart);
    (void)USART1_StartRxToIdleDma();
}
