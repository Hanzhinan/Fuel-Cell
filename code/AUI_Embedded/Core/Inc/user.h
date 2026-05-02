#ifndef __USER_H
#define __USER_H

#include "stm32f4xx.h"


extern uint32_t CAN_RecvID;
void CAN_Filter_Init(void);
void HAL_CAN_RxFifo1Callback(CAN_RxHeaderTypeDef RxMessage,uint8_t *RxData);


void MX_TIM6_Init(void);
void TIM6_PeriodElapsedCallback(TIM_HandleTypeDef *htim);
uint8_t Time_JumpEdge(uint8_t *front, uint8_t *now);
extern uint8_t time_1sec;
extern uint8_t time_20ms;
extern uint8_t time_50ms;
extern uint8_t time_100ms;
extern uint8_t time_500ms;


#endif


