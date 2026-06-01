#ifndef TEMPERATURE_CONTROL_H
#define TEMPERATURE_CONTROL_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

/**
 * @file temperature_control.h
 * @brief 温控模块接口声明，负责电堆温度目标、PID 状态和风扇 PWM 输出。
 *
 * 调用关系：
 * 1. 系统进入启动阶段时调用 TemperatureControlInit() 清空 PID 历史状态并加载固定目标温度。
 * 2. 运行/报警阶段周期调用 TemperatureControlStep()，根据当前温度计算风扇占空比并下发 PWM。
 */

#define TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C ((int16_t)28) /* 温控默认期望温度，单位 degC。 */

#ifndef TEMP_CTRL_USE_NEW
#define TEMP_CTRL_USE_NEW 1U /* 温控算法切换：1=新平滑温控，0=旧 PID 温控，异常时可一键切回旧逻辑。 */
#endif

extern uint16_t FAN_Duty_Data; /* 当前风扇 PWM 命令占空比缓存，供 UI、诊断和状态镜像读取。 */

/* 温控运行状态：保存目标温度、实际温度、误差、积分、温升速度和最近一次输出。 */
typedef struct
{
    float setTempC;      /* 当前目标温度，单位 degC。 */
    float actualTempC;   /* 当前实际温度，单位 degC。 */
    float lastTempC;     /* 上一次实际温度，单位 degC，用于计算温升速度。 */
    float errorC;        /* 当前温差，单位 degC。 */
    float lastErrorC;    /* 上一次温差，单位 degC。 */
    float integralValue; /* PID 积分累计值，用于抑制长期稳态误差。 */
    float rateCPerMin;   /* 滤波后的温升速度，单位 degC/min，用于提前加风。 */
    uint32_t lastTickMs; /* 上一次 PID 执行时间，单位 ms。 */
    uint8_t dutyPct;     /* 最近一次输出的风扇占空比，单位百分比。 */
} TemperatureControlState;

/**
 * @brief 初始化温控状态。
 * @param state 温控状态对象，不能为 NULL。
 * @return 无。
 * @note 进入启动阶段时调用，用于清空上一轮运行留下的 PID 历史量。
 */
void TemperatureControlInit(TemperatureControlState *state);

/**
 * @brief 下发风扇逻辑占空比。
 * @param dutyPct 风扇逻辑占空比，单位百分比；0 表示停风扇，100 表示全速。
 * @return 无。
 * @note 当前风扇 0% 也必须保持 PWM 运行，避免停止 PWM 后硬件默认电平导致全速。
 */
void TempCtrlSetFanDuty(uint16_t dutyPct);

/**
 * @brief 执行一次温控计算并输出风扇 PWM。
 * @param state 温控状态对象，不能为 NULL。
 * @param currentTempC 当前电堆温度，单位 degC。
 * @return 本次输出的风扇占空比，单位百分比；state 为 NULL 时返回 0。
 * @note 本函数内部直接使用 HAL 更新风扇 PWM，调用者不需要重复下发风扇 PWM。
 */
uint8_t TemperatureControlStep(TemperatureControlState *state, float currentTempC);

#ifdef __cplusplus
}
#endif

#endif /* TEMPERATURE_CONTROL_H */
