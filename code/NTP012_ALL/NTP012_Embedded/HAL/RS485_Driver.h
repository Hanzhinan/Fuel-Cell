#ifndef __RS485_DRIVER_H
#define __RS485_DRIVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>
#include <stdbool.h>
#include "usart.h"
#include "tim.h"
#include "sys_config.h"

#define RS485_TX_BUFFER_SIZE 256U

void RS485_DE_RE_RESET(void);
void RS485_DE_RE_SET(void);
HAL_StatusTypeDef RS485_SendResponse_IT(uint8_t *data, uint8_t length);
void RS485_HandleTxComplete(UART_HandleTypeDef *huart);
void RS485_HandleUartError(UART_HandleTypeDef *huart);
uint8_t RS485_IsTxBusy(void);

#ifdef __cplusplus
}
#endif

#endif
