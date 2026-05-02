/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    can.c
  * @brief   This file provides code for the configuration
  *          of the CAN instances.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "can.h"

/* USER CODE BEGIN 0 */
uint32_t CAN_RecvID;
uint8_t CAN_RxBuff[8] = {0};
/* USER CODE END 0 */

CAN_HandleTypeDef hcan1;

/* CAN1 init function */
void MX_CAN1_Init(void)
{

  /* USER CODE BEGIN CAN1_Init 0 */

  /* USER CODE END CAN1_Init 0 */

  /* USER CODE BEGIN CAN1_Init 1 */

  /* USER CODE END CAN1_Init 1 */
  hcan1.Instance = CAN1;
  hcan1.Init.Prescaler = 21;
  hcan1.Init.Mode = CAN_MODE_NORMAL;
  hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan1.Init.TimeSeg1 = CAN_BS1_13TQ;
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
  /* USER CODE BEGIN CAN1_Init 2 */

  /* USER CODE END CAN1_Init 2 */

}

void HAL_CAN_MspInit(CAN_HandleTypeDef* canHandle)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(canHandle->Instance==CAN1)
  {
  /* USER CODE BEGIN CAN1_MspInit 0 */

  /* USER CODE END CAN1_MspInit 0 */
    /* CAN1 clock enable */
    __HAL_RCC_CAN1_CLK_ENABLE();

    __HAL_RCC_GPIOD_CLK_ENABLE();
    /**CAN1 GPIO Configuration
    PD0     ------> CAN1_RX
    PD1     ------> CAN1_TX
    */
    GPIO_InitStruct.Pin = GPIO_PIN_0|GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF9_CAN1;
    HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /* USER CODE BEGIN CAN1_MspInit 1 */

  /* USER CODE END CAN1_MspInit 1 */
  }
}

void HAL_CAN_MspDeInit(CAN_HandleTypeDef* canHandle)
{

  if(canHandle->Instance==CAN1)
  {
  /* USER CODE BEGIN CAN1_MspDeInit 0 */

  /* USER CODE END CAN1_MspDeInit 0 */
    /* Peripheral clock disable */
    __HAL_RCC_CAN1_CLK_DISABLE();

    /**CAN1 GPIO Configuration
    PD0     ------> CAN1_RX
    PD1     ------> CAN1_TX
    */
    HAL_GPIO_DeInit(GPIOD, GPIO_PIN_0|GPIO_PIN_1);

  /* USER CODE BEGIN CAN1_MspDeInit 1 */

  /* USER CODE END CAN1_MspDeInit 1 */
  }
}

/* USER CODE BEGIN 1 */
void CAN_Filter_Init(void)
{
    CAN_FilterTypeDef sFilterConfig;

    /*CAN��������ʼ��*/
    sFilterConfig.FilterBank = 14;                      // ��������1
    sFilterConfig.FilterMode = CAN_FILTERMODE_IDMASK;  // �����ڱ�ʶ������λģʽ
    sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT; // ������λ��Ϊ����32λ��
    /* ʹ�ܱ��ı�ʾ�����������ձ�ʾ�������ݽ��бȶԹ��ˣ���չID�������µľ����������ǵĻ��������FIFO0�� */

    sFilterConfig.FilterIdHigh = (((uint32_t)0x18F68000 << 3) & 0xFFFF0000) >> 16;                  // Ҫ���˵�ID��λ
    sFilterConfig.FilterIdLow = (((uint32_t)0x18F68000 << 3) | CAN_ID_EXT | CAN_RTR_DATA) & 0xFFFF; // Ҫ���˵�ID��λ
    sFilterConfig.FilterMaskIdHigh = (((uint32_t)0xFFFFFF00 << 3) & 0xFFFF0000) >> 16;              // Ҫ���˵�ID��λ
    sFilterConfig.FilterMaskIdLow =
        (((uint32_t)0xFFFFFF00 << 3) | CAN_ID_EXT | CAN_RTR_DATA) & 0xFFFF; // Ҫ���˵�ID��λ
    sFilterConfig.FilterFIFOAssignment = CAN_FILTER_FIFO1;                  // ��������������FIFO 0
    sFilterConfig.FilterActivation = CAN_FILTER_ENABLE;                     // ʹ�ܹ�����
	sFilterConfig.SlaveStartFilterBank = 0;

	if (HAL_CAN_ConfigFilter(&hcan1, &sFilterConfig) != HAL_OK)
	{
		Error_Handler();
	}

    /*CAN��������ʼ��*/
    sFilterConfig.FilterBank = 15;                      // ��������2
    sFilterConfig.FilterMode = CAN_FILTERMODE_IDLIST;  // �����ڱ�ʶ������λģʽ
    sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT; // ������λ��Ϊ����32λ��
    /* ʹ�ܱ��ı�ʾ�����������ձ�ʾ�������ݽ��бȶԹ��ˣ���չID�������µľ����������ǵĻ��������FIFO0�� */

    sFilterConfig.FilterIdHigh = (((uint32_t)0x18F68800 << 3) & 0xFFFF0000) >> 16;                  // Ҫ���˵�ID��λ
    sFilterConfig.FilterIdLow = (((uint32_t)0x18F68800 << 3) | CAN_ID_EXT | CAN_RTR_DATA) & 0xFFFF; // Ҫ���˵�ID��λ
    sFilterConfig.FilterMaskIdHigh = (((uint32_t)0xFFFFFF00 << 3) & 0xFFFF0000) >> 16;              // Ҫ���˵�ID��λ
    sFilterConfig.FilterMaskIdLow =
        (((uint32_t)0xFFFFFF00 << 3) | CAN_ID_EXT | CAN_RTR_DATA) & 0xFFFF; // Ҫ���˵�ID��λ
    sFilterConfig.FilterFIFOAssignment = CAN_FILTER_FIFO1;                  // ��������������FIFO 0
    sFilterConfig.FilterActivation = CAN_FILTER_ENABLE;                     // ʹ�ܹ�����

	if (HAL_CAN_ConfigFilter(&hcan1, &sFilterConfig) != HAL_OK)
	{
		Error_Handler();
	}
	
	if (HAL_CAN_Start(&hcan1) != HAL_OK)
	{
		Error_Handler();
	}
	
	// Enable CAN Module Interrput
	HAL_CAN_ActivateNotification(&hcan1, CAN_IT_TX_MAILBOX_EMPTY);
	HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO1_MSG_PENDING); 
	
	HAL_NVIC_SetPriority(CAN1_RX1_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(CAN1_RX1_IRQn);

	HAL_NVIC_SetPriority(CAN1_TX_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(CAN1_TX_IRQn);
}

void HAL_CAN_RxFifo1Callback(CAN_RxHeaderTypeDef RxMessage,uint8_t *RxData)
{
    if ((RxMessage.IDE == CAN_ID_EXT) && (RxMessage.DLC == 8))
    {
        switch (RxMessage.ExtId)
        {
        case 0x18082750:
            memcpy(RecvUpper, RxData, 8);
            break;
        case 0x18F68800:
            CAN_RecvID = 0x18F68800;
            break;
        case 0x18F68000:
            CAN_RecvID = 0x18F68000;
            // memcpy(CAN_RxBuff,RxData,8);
            break;
        case 0x18F68001:
            CAN_RecvID = 0x18F68001;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68002:
            CAN_RecvID = 0x18F68002;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68003:
            CAN_RecvID = 0x18F68003;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68004:
            CAN_RecvID = 0x18F68004;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68005:
            CAN_RecvID = 0x18F68005;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68006:
            CAN_RecvID = 0x18F68006;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68007:
            CAN_RecvID = 0x18F68007;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68008:
            CAN_RecvID = 0x18F68008;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F68009:
            CAN_RecvID = 0x18F68009;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F6800A:
            CAN_RecvID = 0x18F6800A;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F6800B:
            CAN_RecvID = 0x18F6800B;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        case 0x18F6800C:
            CAN_RecvID = 0x18F6800C;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
		case 0x18F6800D:
            CAN_RecvID = 0x18F6800D;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
		case 0x18F6800E:
            CAN_RecvID = 0x18F6800E;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
		case 0x18F6800F:
            CAN_RecvID = 0x18F6800F;
            memcpy(CAN_RxBuff, RxData, 8);
            break;
        default:
            break;
        }
    }
}
/* USER CODE END 1 */
