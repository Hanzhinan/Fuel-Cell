/**
 * @file tim_callbacks.c
 * @brief 承接 HAL 定时器周期回调，并分发到系统节拍和 DCDC 控制入口。
 *
 * 调用关系：
 * 1. TIM5_IRQHandler()/TIM6_DAC_IRQHandler() 位于 stm32f4xx_it.c。
 * 2. 中断入口调用 HAL_TIM_IRQHandler()。
 * 3. HAL 库回调本文件的 HAL_TIM_PeriodElapsedCallback()。
 * 4. 本文件按 TIM 实例转发：TIM5 调 DCDC_Control_ISR()，TIM6 调 TIM6_PeriodElapsedCallback()。
 *
 * 注意：TIM5 是 DCDC 高频控制节拍，回调内禁止加入耗时逻辑；TIM6 只保留旧系统节拍。
 */

#include "DCDC_TEST_Driver.h"
#include "tim.h"
#include "user.h"

/**
 * @brief HAL 定时器周期回调统一入口。
 * @param htim HAL 定时器句柄，不能为 NULL。
 * @return 无。
 * @note 本函数只做 TIM 实例分发，不在回调里放状态机、通信或打印等耗时任务。
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == NULL)
    {
        /* HAL 理论上不会传空指针，保留防御检查，避免异常情况下解引用。 */
        return;
    }

    if (htim->Instance == TIM6)
    {
        /* TIM6 是旧系统时间片入口，继续保持原有节拍来源不变。 */
        TIM6_PeriodElapsedCallback(htim);
    }
    else if (htim->Instance == TIM5)
    {
        /* TIM5 是 DCDC 高频闭环入口，只转发 DCDC ISR，不能插入其他慢任务。 */
        DCDC_Control_ISR();
    }
    else
    {
        /* 其他定时器当前没有周期回调业务，保持空分支避免误动作。 */
    }
}
