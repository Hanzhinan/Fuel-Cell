/**
 * @file boot_it.c
 * @brief 实现 Bootloader 必需的最小中断入口。
 *
 * 本文件只给 Bootloader 提供 SysTick_Handler()。Bootloader 的 main() 在 HAL_Init()
 * 后依赖 HAL_GetTick() 做短等待和 485 发送超时判断，因此 SysTick 中断必须调用
 * HAL_IncTick()。本文件不引入 App 工程的完整 stm32f4xx_it.c，避免把业务中断和
 * Bootloader 最小启动逻辑混在一起。
 */

#include "stm32f4xx_hal.h"

/**
 * @brief Bootloader 的 SysTick 中断处理函数。
 * @param 无。
 * @return 无。
 * @note HAL_Init() 会配置 1ms SysTick；这里递增 HAL tick，使 HAL_GetTick() 正常工作。
 */
void SysTick_Handler(void)
{
    /* Bootloader 等待跳 App 和 485 发送超时都依赖 HAL tick，必须在 SysTick 中断中递增。 */
    HAL_IncTick();
}
