#ifndef __USER_H
#define __USER_H

/**
 * @file user.h
 * @brief 历史公共声明头文件。
 *
 * 当前仅保留仍被工程引用的定时辅助声明。
 * 旧 CAN host/ecu/bms 链路的过滤入口、接收缓存和旧接收回调声明已移除，
 * 防止后续代码误接回旧通信路径。
 */

#include "stm32f4xx.h"

/**
 * @brief TIM6 初始化函数声明。
 * @param 无。
 * @return 无。
 * @note 该函数由 CubeMX/工程初始化链路提供，本头文件仅保留历史声明。
 */
void MX_TIM6_Init(void);

/**
 * @brief TIM6 周期回调声明。
 * @param htim HAL 定时器句柄。
 * @return 无。
 * @note 当前 tim_callbacks.c 会转发 TIM6 中断到该回调。
 */
void TIM6_PeriodElapsedCallback(TIM_HandleTypeDef *htim);

/**
 * @brief 计算时间标志上升沿。
 * @param front 上一次标志值指针。
 * @param now 当前标志值指针。
 * @return 1 表示检测到上升沿，0 表示未检测到。
 * @note 入参不能为空，具体实现保留在历史时间工具代码中。
 */
uint8_t Time_JumpEdge(uint8_t *front, uint8_t *now);

/** 1 秒周期标志，由历史时间任务维护。 */
extern uint8_t time_1sec;
/** 20 毫秒周期标志，由历史时间任务维护。 */
extern uint8_t time_20ms;
/** 50 毫秒周期标志，由历史时间任务维护。 */
extern uint8_t time_50ms;
/** 100 毫秒周期标志，由历史时间任务维护。 */
extern uint8_t time_100ms;
/** 500 毫秒周期标志，由历史时间任务维护。 */
extern uint8_t time_500ms;

#endif /* __USER_H */
