#include "dcConfig.h"
#include "user.h"
#include "ecu_handle.h"
#include "RS485_Driver.h"

extern void SerialProtocol_Simple_ProcessByte(uint8_t byte);
extern void Modbus_Reset_Rx_Buffer(void);

#if (MOUDLE_TEST_ENABLE == 1)
static uint16_t g_usart1RxDmaLastPos = 0U;

static void USART1_ProcessRxDmaRange(uint16_t start_pos, uint16_t end_pos)
{
    uint16_t index;

    if ((start_pos >= USART1_RX_DMA_BUFFER_SIZE) ||
        (end_pos > USART1_RX_DMA_BUFFER_SIZE) ||
        (start_pos >= end_pos))
    {
        return;
    }

    for (index = start_pos; index < end_pos; index++)
    {
        /* Reuse the existing byte-wise Modbus parser so upper layers stay unchanged. */
        uartRxData = usart1RxDmaBuffer[index];
        SerialProtocol_Simple_ProcessByte(uartRxData);
    }
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    uint16_t current_pos;

    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    current_pos = Size;
    if (current_pos > USART1_RX_DMA_BUFFER_SIZE)
    {
        current_pos = USART1_RX_DMA_BUFFER_SIZE;
    }

    if (current_pos == g_usart1RxDmaLastPos)
    {
        return;
    }

    if (current_pos > g_usart1RxDmaLastPos)
    {
        USART1_ProcessRxDmaRange(g_usart1RxDmaLastPos, current_pos);
    }
    else
    {
        /* Circular DMA wrapped, so feed the tail first and then the head. */
        USART1_ProcessRxDmaRange(g_usart1RxDmaLastPos, USART1_RX_DMA_BUFFER_SIZE);
        USART1_ProcessRxDmaRange(0U, current_pos);
    }

    g_usart1RxDmaLastPos = current_pos;
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    RS485_HandleTxComplete(huart);
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    RS485_HandleUartError(huart);
    __HAL_UART_CLEAR_PEFLAG(huart);
    huart->ErrorCode = HAL_UART_ERROR_NONE;
    g_usart1RxDmaLastPos = 0U;
    Modbus_Reset_Rx_Buffer();
    (void)HAL_UART_DMAStop(huart);
    (void)USART1_StartRxToIdleDma();
}
#endif

void HAL_CAN_RxFifo1MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef RxMessage;
    uint8_t RxData[8];

    HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO1, &RxMessage, RxData);
	/* USER CODE BEGIN CAN_IRQn 0 */
	HAL_CAN_RxFifo1Callback(RxMessage,RxData);
	/* USER CODE END CAN_IRQn 0 */
}

extern void DCDC_Control_ISR(void);
void USER_TIM3_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{

}

void USER_TIM5_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
		DCDC_Control_ISR();
}


void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM6)
    {
        USER_TIM_PeriodElapsedCallback(htim);
    }
		if (htim->Instance == TIM5)
    {
        // TIM5 service
            USER_TIM5_PeriodElapsedCallback(htim);
    }
	if(htim->Instance == TIM3)
	{
		USER_TIM3_PeriodElapsedCallback(htim);
	}
}


void USER_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
	TIM6_PeriodElapsedCallback(htim);
}

void LIB_get_threshold(void)
{
    SysDATE.OV_OUT_val = OV_out_prot_val;
    SysDATE.UV_OUT_val = UV_out_prot_val;
    SysDATE.OC_OUT_I_val = OC_out_I_prot_val;

    SysDATE.UV_IN_val = UV_in_prot_val;
    SysDATE.OV_IN_val = OV_in_prot_val;
    SysDATE.OC_IN_I_val = OC_in_I_prot_val;

    SysDATE.IN_I_RATIO = DCDC_IN_I_RATIO;
    SysDATE.IN_V_RATIO = DCDC_IN_V_RATIO;
    SysDATE.OUT_I_RATIO = DCDC_OUT_I_RATIO;
    SysDATE.OUT_V_RATIO = DCDC_OUT_V_RATIO;
#if defined NT30AUDI_V1_0 || NT30AUDI_V2_0  || NT30AUDI_V2_1
    SysDATE.DC_V_D_RATIO = DCDC_OUT_V_D_RATIO;
    SysDATE.DC_L_I_RATIO = DCDC_L_I_RATIO;
#endif
}
