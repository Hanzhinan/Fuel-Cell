/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    gpio.h
  * @brief   This file contains all the function prototypes for
  *          the gpio.c file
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
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __GPIO_H__
#define __GPIO_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#define HSD1_Status HAL_GPIO_ReadPin(HSD_INH2_GPIO_Port, HSD_INH2_Pin)
#define HSD2_Status HAL_GPIO_ReadPin(HSD_OUTH2_GPIO_Port, HSD_OUTH2_Pin)

#define HSD1_ENABLE HAL_GPIO_WritePin(HSD_INH2_GPIO_Port, HSD_INH2_Pin, GPIO_PIN_SET)
#define HSD1_DISABLE HAL_GPIO_WritePin(HSD_INH2_GPIO_Port, HSD_INH2_Pin, GPIO_PIN_RESET)
#define HSD2_ENABLE HAL_GPIO_WritePin(HSD_OUTH2_GPIO_Port, HSD_OUTH2_Pin, GPIO_PIN_SET)
#define HSD2_DISABLE HAL_GPIO_WritePin(HSD_OUTH2_GPIO_Port, HSD_OUTH2_Pin, GPIO_PIN_RESET)
#define HSD3_ENABLE HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET)
#define HSD3_DISABLE HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_RESET)
#define HSD4_ENABLE HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_SET)
#define HSD4_DISABLE HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_RESET)

#define DC_FAN_ENABLE ((void)0)
#define DC_FAN_DISABLE ((void)0)

#define USART_RECEIVE_ENABLE HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_RESET);
#define USART_SEND_ENABLE HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);

#define DCL_ENABLE HAL_GPIO_WritePin(GPIOD, GPIO_PIN_11, GPIO_PIN_SET);
#define DCL_DISABLE HAL_GPIO_WritePin(GPIOD, GPIO_PIN_11, GPIO_PIN_RESET);

#define CAN_ENABLE HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_RESET);
#define CAN_DISABLE HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_SET);

#define POWER12V_ENABLE HAL_GPIO_WritePin(GPIOC, GPIO_PIN_12, GPIO_PIN_SET);
#define POWER12V_DISABLE HAL_GPIO_WritePin(GPIOC, GPIO_PIN_12, GPIO_PIN_RESET);
/* USER CODE END Includes */

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

void MX_GPIO_Init(void);

/* USER CODE BEGIN Prototypes */

/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif
#endif /*__ GPIO_H__ */

