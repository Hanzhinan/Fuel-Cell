#include "dcConfig.h"
#include "user.h"
#include "ecu_handle.h"

extern void SerialProtocol_Simple_ProcessByte(uint8_t byte);

#if (MOUDLE_TEST_ENABLE == 1)
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) //485
{
    if (huart->Instance == USART1)
    {
        /* USER CODE BEGIN USART1_IRQn 0 */
#if 0
		SerialProtocol_ProcessByte(uartRxData);
#endif
//		checkUartUpdateComm(uartRxData);
		/* USER CODE END USART1_IRQn 0 */
//		DcTest_ProcessByte(uartRxData);
		SerialProtocol_Simple_ProcessByte(uartRxData);
		HAL_UART_Receive_IT(&huart1, &uartRxData, 1);
    }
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
        // 电流环 / 调度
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
