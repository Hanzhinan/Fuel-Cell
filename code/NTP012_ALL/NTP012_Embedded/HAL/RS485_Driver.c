#include "RS485_Driver.h"

//Set Rs485 as Receive Mode
void RS485_DE_RE_RESET(void)
{
	HAL_Delay(1);
	HAL_GPIO_WritePin(RS485_DIR_GPIO_Port,RS485_DIR_Pin,GPIO_PIN_RESET);
}

//Set Rs485 as Send Mode
void RS485_DE_RE_SET(void)
{
	HAL_GPIO_WritePin(RS485_DIR_GPIO_Port,RS485_DIR_Pin,GPIO_PIN_SET);
	HAL_Delay(1);
}

//Rs485 Send Funcation
HAL_StatusTypeDef RS485_SendResponse_IT(uint8_t *data, uint8_t length)
{

	RS485_DE_RE_SET();
	
	if(HAL_UART_Transmit(&huart1, data, length,200) != HAL_OK)
	{
		RS485_DE_RE_RESET();
		return HAL_ERROR;
	}
	
	RS485_DE_RE_RESET();

	return HAL_OK;
}

