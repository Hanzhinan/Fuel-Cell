/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    adc.h
  * @brief   This file contains all the function prototypes for
  *          the adc.c file
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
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
#ifndef __ADC_H__
#define __ADC_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#define SC1  0x00U
#define SC2  0x01U
#define SC3  0x02U
#define SC4  0x03U
#define SC5  0x04U
#define SC6  0x05U
#define SC7  0x06U
/* USER CODE END Includes */

extern ADC_HandleTypeDef hadc1;

extern ADC_HandleTypeDef hadc2;

/* ADC3 只用于 DCDC 输入电流 PWM 定相采样验证，不替代 ADC2 原有控制/保护采样。 */
extern ADC_HandleTypeDef hadc3;

/* ADC3 DMA 只保存一路输入电流定相采样最新值，不参与原 ADC2 DMA 控制/保护采样。 */
extern DMA_HandleTypeDef hdma_adc3;

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

void MX_ADC1_Init(void);
void MX_ADC2_Init(void);
/* 初始化 ADC3 定相采样：由 TIM3_CH4 经 TIM3_TRGO 触发，用于验证输入电流同步采样降噪效果。 */
void MX_ADC3_Init(void);

/* USER CODE BEGIN Prototypes */

/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif

#endif /* __ADC_H__ */

