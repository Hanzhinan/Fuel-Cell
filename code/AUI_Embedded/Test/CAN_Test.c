/* Includes ------------------------------------------------------------------------*/
#include "can.h"


#if MOUDLE_TEST_ENABLE

/* Private variable ----------------------------------------------------------------*/
uint8_t can_tx_data[8];
uint8_t can_rx_data[8];
uint32_t can_tx_mailbox;
uint8_t can_tx_communication_ok = 0;
uint8_t can_rx_communication_ok = 0;

/* Test Funcation ------------------------------------------------------------------*/
// FIFO 0 Completion Interrupt
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
	CAN_RxHeaderTypeDef rx_header;
	
	if(hcan->Instance == CAN1)
	{
		HAL_CAN_GetRxMessage(hcan,CAN_RX_FIFO0,&rx_header,can_rx_data);
		can_rx_communication_ok = 1;
	}
}

// Mailbox 0 - Callback function for sending completion
void HAL_CAN_TxMailbox0CompleteCallback(CAN_HandleTypeDef *hcan)
{
	if(hcan->Instance == CAN1)
	{
		can_tx_communication_ok = 1;
	}
}

// Mailbox 1 - Callback function for sending completion
void HAL_CAN_TxMailbox1CompleteCallback(CAN_HandleTypeDef *hcan)
{
	if(hcan->Instance == CAN1)
	{
		can_tx_communication_ok = 1;
	}
}

// Mailbox 2 - Callback function for sending completion
void HAL_CAN_TxMailbox2CompleteCallback(CAN_HandleTypeDef *hcan)
{
	if(hcan->Instance == CAN1)
	{
		can_tx_communication_ok = 1;
	}
}

// CAN module loopback mode initialization
void CAN_Lookback_Init_Test(void)
{
	// CAN Module Deinit
	HAL_CAN_DeInit(&hcan1);

	// Loockback Basic Config
	hcan1.Instance = CAN1;
	hcan1.Init.Prescaler = 21;
	hcan1.Init.Mode = CAN_MODE_LOOPBACK;
	hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
	hcan1.Init.TimeSeg1 = CAN_BS1_5TQ;
	hcan1.Init.TimeSeg2 = CAN_BS2_2TQ;
	hcan1.Init.TimeTriggeredMode = DISABLE;
	hcan1.Init.AutoBusOff = DISABLE;
	hcan1.Init.AutoWakeUp = DISABLE;
	hcan1.Init.AutoRetransmission = DISABLE;
	hcan1.Init.ReceiveFifoLocked = DISABLE;
	hcan1.Init.TransmitFifoPriority = DISABLE;

	if (HAL_CAN_Init(&hcan1) != HAL_OK)
	{
		Error_Handler();
	}
}

// CAN filter initialization
void CAN_Filter_Init_Test(void)
{
	CAN_FilterTypeDef can_filter;
	
	// CAN filter Basic Config
	can_filter.FilterIdHigh = 0x0000;
	can_filter.FilterIdLow = 0x0000;
	can_filter.FilterMaskIdHigh = 0x0000;
	can_filter.FilterMaskIdLow = 0x0000;
	can_filter.FilterFIFOAssignment = CAN_RX_FIFO0;
	can_filter.FilterBank = 0;
	can_filter.FilterMode = CAN_FILTERMODE_IDMASK;
	can_filter.FilterScale = CAN_FILTERSCALE_32BIT;
	can_filter.FilterActivation = ENABLE;
	can_filter.SlaveStartFilterBank = 14;

	if (HAL_CAN_ConfigFilter(&hcan1, &can_filter) != HAL_OK)
	{
		Error_Handler();
	}

	if (HAL_CAN_Start(&hcan1) != HAL_OK)
	{
		Error_Handler();
	}

	// Enable CAN Module Interrput
	HAL_CAN_ActivateNotification(&hcan1, CAN_IT_TX_MAILBOX_EMPTY);
	HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING); 
	
	HAL_NVIC_SetPriority(CAN1_RX0_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(CAN1_RX0_IRQn);

	HAL_NVIC_SetPriority(CAN1_TX_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(CAN1_TX_IRQn);
}

// CAN Module Send Funcation
uint8_t CAN_Send_Test(void)
{
	CAN_TxHeaderTypeDef tx_header;
	
	// Send frame header configuration
	tx_header.StdId = 0x123;
	tx_header.ExtId = 0;
	tx_header.IDE = CAN_ID_STD;
	tx_header.DLC = 8;
	tx_header.TransmitGlobalTime = DISABLE;
	
	for( int i = 0 ; i < 8 ; i++ )
	{
		can_tx_data[i] = i;
	}
	
	if(HAL_CAN_AddTxMessage(&hcan1,&tx_header,can_tx_data,&can_tx_mailbox) != HAL_OK)
	{
		return 1;
	}
	
	return 0;
}

// CAN Module Lookback Test
void CAN_Lookback_Test(void)
{
	CAN_Lookback_Init_Test();
	CAN_Filter_Init_Test();
	while(1)
	{
		int i =0;
		while( i < 10 )
		{
			CAN_Send_Test();
			HAL_Delay(500);
			i++;
		}
		
		while(can_tx_communication_ok == 0 || can_rx_communication_ok ==0 )
		{
			HAL_Delay(10);
		}
		
		can_tx_communication_ok = can_rx_communication_ok = 0;
		
		for( int i = 0 ; i < 8 ; i++ )
		{
			if(can_tx_data[i] != can_rx_data[i])
			{
				break;
			}
		}
		
		HAL_Delay(500);
	}
}

// CAN Module Test
void CAN_Module_Test(void)
{
	CAN_Filter_Init_Test();
	
	while(1)
	{
		int i =0;
		while( i < 10 )
		{
			CAN_Send_Test();
			HAL_Delay(500);
			i++;
		}
		
		while(can_tx_communication_ok == 0 || can_rx_communication_ok ==0 )
		{
			HAL_Delay(10);
		}
		
		can_tx_communication_ok = can_rx_communication_ok = 0;
		
		for( int i = 0 ; i < 8 ; i++ )
		{
			//printf("%d ",can_rx_data[i]);
			//printf("\r\n");
		}
		
		memset(can_rx_data,0,8);
		
		HAL_Delay(500);
	}
}

#endif
