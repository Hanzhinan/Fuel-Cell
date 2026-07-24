/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    can.c
  * @brief   CAN1 底层外设初始化文件。
  *
  * 本文件只保留 STM32 HAL/CubeMX 生成的 CAN1 外设初始化入口：
  * 1. MX_CAN1_Init()：配置 CAN1 外设基础参数。
  * 2. HAL_CAN_MspInit()：打开 CAN1 时钟并初始化 PD0/PD1 复用引脚。
  * 3. HAL_CAN_MspDeInit()：关闭 CAN1 时钟并释放 PD0/PD1 引脚。
  *
  * 旧 host/ecu/bms 链路使用的业务过滤入口和业务接收回调已删除。
  * 当前 CAN 收帧自检统一由 can_transport.c 配置过滤器和处理中断回调。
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
/* USER CODE END 0 */

/** CAN1 HAL 句柄，由 MX_CAN1_Init() 初始化，并供 can_transport.c 使用。 */
CAN_HandleTypeDef hcan1;

/**
  * @brief CAN1 外设初始化入口。
  * @param 无。
  * @return 无。
  * @note 这里只配置 CAN1 基础时序和工作模式；过滤器、启动和接收中断由 can_transport.c 负责。
  */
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
    /* CAN 基础初始化失败时进入统一错误处理，避免后续自检误认为 CAN 已经可用。 */
    Error_Handler();
  }

  /* USER CODE BEGIN CAN1_Init 2 */

  /* USER CODE END CAN1_Init 2 */
}

/**
  * @brief CAN MSP 初始化回调。
  * @param canHandle HAL CAN 句柄。
  * @return 无。
  * @note HAL_CAN_Init() 内部调用；只处理 CAN1 的时钟和 PD0/PD1 复用配置。
  */
void HAL_CAN_MspInit(CAN_HandleTypeDef *canHandle)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  if (canHandle->Instance == CAN1)
  {
  /* USER CODE BEGIN CAN1_MspInit 0 */

  /* USER CODE END CAN1_MspInit 0 */

    __HAL_RCC_CAN1_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    /* PD0/PD1 是当前工程 CAN1 RX/TX 引脚，保持 CubeMX 生成的 AF9 配置。 */
    GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF9_CAN1;
    HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /* USER CODE BEGIN CAN1_MspInit 1 */

  /* USER CODE END CAN1_MspInit 1 */
  }
}

/**
  * @brief CAN MSP 反初始化回调。
  * @param canHandle HAL CAN 句柄。
  * @return 无。
  * @note HAL_CAN_DeInit() 内部调用；释放 CAN1 时钟和 PD0/PD1 引脚。
  */
void HAL_CAN_MspDeInit(CAN_HandleTypeDef *canHandle)
{
  if (canHandle->Instance == CAN1)
  {
  /* USER CODE BEGIN CAN1_MspDeInit 0 */

  /* USER CODE END CAN1_MspDeInit 0 */

    __HAL_RCC_CAN1_CLK_DISABLE();

    /* CAN1 停用时释放 RX/TX 引脚，避免残留复用状态影响后续调试。 */
    HAL_GPIO_DeInit(GPIOD, GPIO_PIN_0 | GPIO_PIN_1);

  /* USER CODE BEGIN CAN1_MspDeInit 1 */

  /* USER CODE END CAN1_MspDeInit 1 */
  }
}

/* USER CODE BEGIN 1 */
/* USER CODE END 1 */
