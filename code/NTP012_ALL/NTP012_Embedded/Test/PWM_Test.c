/* Includes ------------------------------------------------------------------------*/
#include "tim.h"


void Test_PWM(void);
#if MOUDLE_TEST_ENABLE

/* Test Funcation ------------------------------------------------------------------*/


void TIM1_PWM_Blower_SetDutyCycle(uint16_t dutyCycle)
{
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_4, dutyCycle);
}

void TIM1_PWM_FAN_SetDutyCycle(uint16_t dutyCycle)
{
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, dutyCycle);
}

void TIM4_Capture_Start(void)
{
    HAL_TIM_IC_Start_IT(&htim4, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_IT(&htim4, TIM_CHANNEL_2);
}


void Test_PWM(void)
{

    TIM1_PWM_Blower_SetDutyCycle(200);
    TIM1_PWM_FAN_SetDutyCycle(300);
    
    TIM4_Capture_Start();

    HAL_Delay(1000);
}

#endif
