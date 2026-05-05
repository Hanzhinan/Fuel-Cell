#include "RS485_Driver.h"

#include <string.h>

/* Keep one static TX buffer because Modbus response data is built on the stack
 * in HyBMS_Simple_Callback(), while UART interrupt transmission completes later.
 */
static uint8_t g_rs485TxBuffer[RS485_TX_BUFFER_SIZE];
static volatile uint8_t g_rs485TxBusy = 0U;

void RS485_DE_RE_RESET(void)
{
    HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_RESET);
}

void RS485_DE_RE_SET(void)
{
    HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, GPIO_PIN_SET);
}

uint8_t RS485_IsTxBusy(void)
{
    return g_rs485TxBusy;
}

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

    /* Copy first so the caller can return immediately after starting IT TX. */
    (void)memcpy(g_rs485TxBuffer, data, length);

    RS485_DE_RE_SET();
    g_rs485TxBusy = 1U;

    status = HAL_UART_Transmit_IT(&huart1, g_rs485TxBuffer, length);
    if (status != HAL_OK)
    {
        g_rs485TxBusy = 0U;
        RS485_DE_RE_RESET();
    }

    return status;
}

void RS485_HandleTxComplete(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    g_rs485TxBusy = 0U;
    RS485_DE_RE_RESET();
}

void RS485_HandleUartError(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    g_rs485TxBusy = 0U;
    RS485_DE_RE_RESET();
}
