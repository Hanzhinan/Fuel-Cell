#ifndef __DC_PERIPHERAL_H
#define __DC_PERIPHERAL_H

#include "stm32f4xx_hal.h"


void Error_Handler(void);

void MX_ADC2_Init(void);
void ADC2_DMA_Init(void);
void ADC2_MspInit(ADC_HandleTypeDef *adcHandle);
void ADC2_MspDeInit(ADC_HandleTypeDef *adcHandle);

extern ADC_HandleTypeDef hadc2;
extern DMA_HandleTypeDef hdma_adc2;


void TIM1_Base_MspInit(TIM_HandleTypeDef* tim_baseHandle);
void TIM1_Base_MspDeInit(TIM_HandleTypeDef* tim_baseHandle);
void MX_TIM1_Init(void);

void TIM5_Base_MspInit(TIM_HandleTypeDef* tim_baseHandle);
void TIM5_Base_MspDeInit(TIM_HandleTypeDef* tim_baseHandle);
void MX_TIM5_Init(void);

extern TIM_HandleTypeDef htim1;
extern TIM_HandleTypeDef htim5;


#endif


