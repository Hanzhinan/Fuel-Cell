#include "temperature_control.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "tim.h"

/**
 * @file temperature_control.c
 * @brief 温控模块实现，负责期望温度参数、风扇 PID 计算和 PWM 输出。
 *
 * 调用关系：
 * 1. 参数初始化或 Flash 读取时调用 TemperatureControlSetTargetTempC() 设置期望温度。
 * 2. 系统进入启动阶段时调用 TemperatureControlInit() 清空 PID 历史状态。
 * 3. 运行/报警阶段周期调用 TemperatureControlStep()，根据当前电堆温度计算风扇占空比。
 *
 * 注意：本文件只控制风扇 PWM，不参与电堆温度保护；温度保护仍由 sys_prot.c 负责。
 */

#define TEMPERATURE_CONTROL_DEFAULT_DT_S 0.1f              /* 首次执行或 tick 异常时使用的默认周期，单位 s。 */
#define TEMPERATURE_CONTROL_KP 8.0f                        /* 温控 PID 比例系数，沿用旧版本参数。 */
#define TEMPERATURE_CONTROL_KI 0.3f                        /* 温控 PID 积分系数，必须保持非 0，积分限幅计算会使用除法。 */
#define TEMPERATURE_CONTROL_KD 5.0f                        /* 温控 PID 微分系数，沿用旧版本参数。 */
#define TEMPERATURE_CONTROL_BASE_OFFSET 36.0f              /* 基础占空比偏置，用于接近目标温度时保留基础散热。 */
#define TEMPERATURE_CONTROL_INTEGRAL_HIGH_LIMIT 60.0f      /* PID 积分输出上限分子，避免长时间温差导致积分过大。 */
#define TEMPERATURE_CONTROL_INTEGRAL_LOW_LIMIT -10.0f      /* PID 积分输出下限分子，避免温度低于目标时积分反向过大。 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_HIGH_A 14.0f  /* 输入电流高负载托底阈值，单位 A。 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_MID_A 8.0f    /* 输入电流中负载托底阈值，单位 A。 */
#define TEMPERATURE_CONTROL_OUTPUT_FORCE_CURRENT_HIGH_A 5.5f  /* 输出电流高负载托底阈值，单位 A。 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_HIGH_PCT 70.0f   /* 输入高负载时风扇占空比下限，单位百分比。 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_MID_PCT 30.0f    /* 输入中负载时风扇占空比下限，单位百分比。 */
#define TEMPERATURE_CONTROL_OUTPUT_FORCE_DUTY_HIGH_PCT 80.0f  /* 输出高负载时风扇占空比下限，单位百分比。 */
#define TEMPERATURE_CONTROL_DUTY_MIN_PCT 0.0f              /* 风扇占空比下限，单位百分比。 */
#define TEMPERATURE_CONTROL_DUTY_MAX_PCT 100.0f            /* 风扇占空比上限，单位百分比。 */
#define TEMPERATURE_CONTROL_PWM_FREQ_HZ 25000U             /* 风扇 PWM 频率，沿用旧版本 25kHz。 */
#define TEMPERATURE_CONTROL_PWM_ENABLE 1U                  /* PWM_SETState() 使能参数，1 表示打开输出。 */

/**
 * @brief 计算兼容 HAL tick 回绕的时间差。
 * @param nowTickMs 当前 HAL tick，单位 ms。
 * @param lastTickMs 上一次 HAL tick，单位 ms。
 * @return 两次 tick 的间隔，单位 ms。
 * @note HAL tick 为 32 位递增计数，发生回绕时按无符号范围补偿，避免 PID 周期变成负数。
 */
static uint32_t TemperatureControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs);

/**
 * @brief 对风扇占空比做负载托底和最终限幅。
 * @param dutyPct PID 原始输出占空比，单位百分比。
 * @return 限幅后的风扇占空比，单位百分比。
 * @note 输入/输出电流较大时提高最低风扇占空比，避免高负载下散热响应过慢。
 */
static uint8_t TemperatureControlLimitDuty(float dutyPct);

static uint32_t TemperatureControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs)
{
    uint32_t elapsedMs = 0U;

    if (nowTickMs >= lastTickMs)
    {
        /* 正常递增时直接相减，保持 PID 周期和 HAL tick 一致。 */
        elapsedMs = nowTickMs - lastTickMs;
    }
    else
    {
        /* tick 回绕时按 32 位无符号计数补偿，防止 delta time 异常变小或变负。 */
        elapsedMs = (0xFFFFFFFFU - lastTickMs) + nowTickMs + 1U;
    }

    return elapsedMs;
}

static uint8_t TemperatureControlLimitDuty(float dutyPct)
{
    float finalDutyPct = dutyPct;

    if (DCDC_Current_IN > TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_HIGH_A)
    {
        if (finalDutyPct < TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_HIGH_PCT)
        {
            /* 输入电流接近上限时提高风扇下限，优先保证 DCDC 输入侧散热。 */
            finalDutyPct = TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_HIGH_PCT;
        }
    }
    else if (DCDC_Current_IN > TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_MID_A)
    {
        if (finalDutyPct < TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_MID_PCT)
        {
            /* 中等输入负载时保留较小托底，避免温控输出长时间停在低占空比。 */
            finalDutyPct = TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_MID_PCT;
        }
    }
    else
    {
        /* 输入电流未达到托底阈值时，保持 PID 原始输出。 */
    }

    if ((DCDC_Current_OUT > TEMPERATURE_CONTROL_OUTPUT_FORCE_CURRENT_HIGH_A) &&
        (finalDutyPct < TEMPERATURE_CONTROL_OUTPUT_FORCE_DUTY_HIGH_PCT))
    {
        /* 输出侧高负载时把风扇占空比托到 80%，避免母线侧发热滞后。 */
        finalDutyPct = TEMPERATURE_CONTROL_OUTPUT_FORCE_DUTY_HIGH_PCT;
    }

    if (finalDutyPct > TEMPERATURE_CONTROL_DUTY_MAX_PCT)
    {
        /* 最终钳位到硬件允许上限，防止异常 PID 输出写入非法 PWM。 */
        finalDutyPct = TEMPERATURE_CONTROL_DUTY_MAX_PCT;
    }
    else if (finalDutyPct < TEMPERATURE_CONTROL_DUTY_MIN_PCT)
    {
        /* 负占空比没有硬件意义，统一压到 0。 */
        finalDutyPct = TEMPERATURE_CONTROL_DUTY_MIN_PCT;
    }
    else
    {
        /* 占空比已经在合法范围内，无需额外处理。 */
    }

    return (uint8_t)finalDutyPct;
}

void TemperatureControlSetTargetTempC(int16_t targetTempC)
{
    /* 期望温度统一从温控模块入口写入，避免 Flash 默认值直接决定温控语义。 */
    PileTargetTempterature = targetTempC;
}

void TemperatureControlInit(TemperatureControlState *state)
{
    if (state == NULL)
    {
        /* 调用方传入空指针时不能初始化 PID 状态，直接返回避免破坏外部内存。 */
        return;
    }

    /* 启动阶段清空 PID 历史量，避免继承上一轮运行的积分和微分状态。 */
    state->setTempC = (float)PileTargetTempterature;
    state->actualTempC = 0.0f;
    state->errorC = 0.0f;
    state->lastErrorC = 0.0f;
    state->integralValue = 0.0f;
    state->lastTickMs = 0U;
    state->dutyPct = 0U;
}

uint8_t TemperatureControlStep(TemperatureControlState *state, float currentTempC)
{
    uint32_t nowTickMs = 0U;
    uint32_t elapsedMs = 0U;
    float deltaTimeS = TEMPERATURE_CONTROL_DEFAULT_DT_S;
    float proportionalTerm = 0.0f;
    float integralTerm = 0.0f;
    float derivativeTerm = 0.0f;
    float derivativeValue = 0.0f;
    float outputDutyPct = 0.0f;
    float integralHighLimit = 0.0f;
    float integralLowLimit = 0.0f;

    if (state == NULL)
    {
        /* 无状态对象时不能安全计算 PID，返回 0 表示本次没有有效输出。 */
        return 0U;
    }

    nowTickMs = HAL_GetTick();
    state->actualTempC = currentTempC;
    state->setTempC = (float)PileTargetTempterature;

    if (state->lastTickMs != 0U)
    {
        /* 非首次执行时使用实际周期，避免积分和微分项随任务抖动而明显失真。 */
        elapsedMs = TemperatureControlGetElapsedMs(nowTickMs, state->lastTickMs);
        deltaTimeS = ((float)elapsedMs) / 1000.0f;
    }

    if (deltaTimeS <= 0.0f)
    {
        /* tick 异常或同一 tick 内重复调用时使用默认周期，避免后续微分除以 0。 */
        deltaTimeS = TEMPERATURE_CONTROL_DEFAULT_DT_S;
    }

    state->errorC = currentTempC - state->setTempC;

    if (state->lastTickMs == 0U)
    {
        /* 首次执行时把上一拍误差对齐到当前误差，避免微分项产生启动尖峰。 */
        state->lastErrorC = state->errorC;
    }

    proportionalTerm = TEMPERATURE_CONTROL_KP * state->errorC;

    /* 积分项用于补偿长期温差，后面会做上下限钳位，防止积分饱和。 */
    state->integralValue += state->errorC * deltaTimeS;
    integralHighLimit = TEMPERATURE_CONTROL_INTEGRAL_HIGH_LIMIT / TEMPERATURE_CONTROL_KI;
    integralLowLimit = TEMPERATURE_CONTROL_INTEGRAL_LOW_LIMIT / TEMPERATURE_CONTROL_KI;

    if (state->integralValue > integralHighLimit)
    {
        state->integralValue = integralHighLimit;
    }
    else if (state->integralValue < integralLowLimit)
    {
        state->integralValue = integralLowLimit;
    }
    else
    {
        /* 积分值在安全范围内时保持原值，不额外干预 PID 响应。 */
    }

    integralTerm = TEMPERATURE_CONTROL_KI * state->integralValue;

    if ((deltaTimeS > 0.0f) && (state->lastErrorC != state->errorC))
    {
        /* 只有误差变化时才计算微分，减少温度采样轻微抖动导致的输出放大。 */
        derivativeValue = (state->errorC - state->lastErrorC) / deltaTimeS;
    }

    derivativeTerm = TEMPERATURE_CONTROL_KD * derivativeValue;

    /* 基础偏置沿用旧逻辑，保证接近目标温度时风扇仍保留基础散热能力。 */
    outputDutyPct = proportionalTerm + integralTerm + derivativeTerm + TEMPERATURE_CONTROL_BASE_OFFSET;

    if (outputDutyPct < 0.0f)
    {
        /* 进入托底和限幅前先压到 0，避免负值影响后续占空比判断。 */
        outputDutyPct = 0.0f;
    }

    state->dutyPct = TemperatureControlLimitDuty(outputDutyPct);
    state->lastErrorC = state->errorC;
    state->lastTickMs = nowTickMs;

    /* 温控模块直接下发风扇 PWM，调用方只需要按周期提供当前温度。 */
    PWM_SETState(PWM_FAN_ctrl1, TEMPERATURE_CONTROL_PWM_FREQ_HZ, state->dutyPct, TEMPERATURE_CONTROL_PWM_ENABLE);

    return state->dutyPct;
}
