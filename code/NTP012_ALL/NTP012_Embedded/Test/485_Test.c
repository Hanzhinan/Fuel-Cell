/* Includes ------------------------------------------------------------------------*/
#include "usart.h"
#include "main.h"

#if MOUDLE_TEST_ENABLE 

/* Private variable ----------------------------------------------------------------*/
uint8_t rs485_tx_buffer[256];
uint8_t rs485_rx_buffer[256];
uint8_t rs485_rx_ready  = 0;
uint8_t rs485_tx_ready  = 0;
uint16_t rs485_rx_length = 0;

/* Test Funcation ------------------------------------------------------------------*/
//Set Rs485 as Receive Mode
void RS485_DE_RE_RESET_TEST(void)
{
	HAL_Delay(1);
	HAL_GPIO_WritePin(RS485_DIR_GPIO_Port,RS485_DIR_Pin,GPIO_PIN_RESET);
}

//Set Rs485 as Send Mode
void RS485_DE_RE_SET_TEST(void)
{
	HAL_GPIO_WritePin(RS485_DIR_GPIO_Port,RS485_DIR_Pin,GPIO_PIN_SET);
	HAL_Delay(1);
}

//Rs485 Send Funcation
void RS485_Send_Data_Test(uint8_t *data,uint16_t len)
{
	if(len > 256)return;
	
	RS485_DE_RE_SET_TEST();
	
	if(HAL_UART_Transmit_IT(&huart1, data, len) != HAL_OK)
	{
		RS485_DE_RE_RESET_TEST();
		rs485_tx_ready = 1;
		return;
	}
	rs485_tx_ready = 0;
}

//Rs485 Start Receive
void RS485_Start_Receive_Test(void)
{
    RS485_DE_RE_RESET_TEST();
    
    __HAL_UART_ENABLE_IT(&huart1, UART_IT_IDLE);
    
    HAL_UART_Receive_IT(&huart1, rs485_rx_buffer, sizeof(rs485_rx_buffer));
}

//Send Cplt Callback
void RS485_Test_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
		rs485_tx_ready = 1;

		//Set Rs485 as Receive Mode
        RS485_DE_RE_RESET_TEST();
        
		//Return Receive State
        RS485_Start_Receive_Test();
    }
}

//Receive Cplt Callback
//void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
//{
//    if (huart->Instance == USART1)
//    {
//        rs485_rx_ready = 1;
//        rs485_rx_length = sizeof(rs485_rx_buffer);

//        RS485_Start_Receive_Test();
//    }
//}

//Bus Idle Callback
void HAL_UART_IdleCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        uint16_t received_length;
        
        received_length = sizeof(rs485_rx_buffer) - huart1.RxXferCount;
        
        if (received_length > 0)
        {
            rs485_rx_ready = 1;
            rs485_rx_length = received_length;

            HAL_UART_AbortReceive_IT(huart);

            RS485_Start_Receive_Test();
        }
    }
}

//Rs485 Test Funcation
void RS485_Basic_Test(void)
{
	for(int i = 0 ; i < 256 ; i++ )
	{
		rs485_tx_buffer[i] = i;
	}
	
	RS485_Start_Receive_Test();
	
	RS485_Send_Data_Test(rs485_tx_buffer,256);
	
	while(rs485_tx_ready == 0 || rs485_rx_ready == 0 )
	{
		HAL_Delay(10);
	}
	
	rs485_tx_ready = rs485_rx_ready = 0;
	
	if(rs485_rx_length == 256)
	{
		for(int i = 0; i < 256 ; i++)
		{
			if(rs485_tx_buffer[i] != rs485_rx_buffer[i])
			{
				return;
			}
		}
	}	
}

#endif
