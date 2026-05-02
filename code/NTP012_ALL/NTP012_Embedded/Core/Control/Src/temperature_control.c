#include "temperature_control.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "tim.h"

/* 温控模块实现文件。
 * 本文件把旧版 sys_ctrl.c 中的 temp_pid_Init()、limit_duty()、temp_control()
 * 抽离为独立模块，但保持原控制策略不变。
 * 典型调用顺序为：
 * 1. 启动阶段调用 TemperatureControlInit() 清空温控历史状态。
 * 2. 运行/告警阶段周期调用 TemperatureControlStep()。
 * 3. TemperatureControlStep() 内部完成限幅并直接下发风扇 PWM。
 */

#define TEMPERATURE_CONTROL_DEFAULT_DT_S 0.1f /* 首次执行时的默认周期，避免未初始化时间戳导致微分异常 */
#define TEMPERATURE_CONTROL_KP 8.0f /* 旧版温控比例系数 */
#define TEMPERATURE_CONTROL_KI 0.3f /* 旧版温控积分系数 */
#define TEMPERATURE_CONTROL_KD 5.0f /* 旧版温控微分系数 */
#define TEMPERATURE_CONTROL_BASE_OFFSET 36.0f /* 旧版温控基础占空比偏置 */
#define TEMPERATURE_CONTROL_INTEGRAL_HIGH_LIMIT 60.0f /* 旧版积分上限分子 */
#define TEMPERATURE_CONTROL_INTEGRAL_LOW_LIMIT -10.0f /* 旧版积分下限分子 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_HIGH_A 14.0f /* 输入电流高负载托底阈值 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_MID_A 8.0f /* 输入电流中负载托底阈值 */
#define TEMPERATURE_CONTROL_OUTPUT_FORCE_CURRENT_HIGH_A 5.5f /* 输出电流高负载托底阈值 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_HIGH_PCT 70.0f /* 输入高负载时的占空比下限 */
#define TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_MID_PCT 30.0f /* 输入中负载时的占空比下限 */
#define TEMPERATURE_CONTROL_OUTPUT_FORCE_DUTY_HIGH_PCT 80.0f /* 输出高负载时的占空比下限 */
#define TEMPERATURE_CONTROL_DUTY_MIN_PCT 0.0f /* 风扇占空比下限 */
#define TEMPERATURE_CONTROL_DUTY_MAX_PCT 100.0f /* 风扇占空比上限 */
#define TEMPERATURE_CONTROL_PWM_FREQ_HZ 25000U /* 旧版风扇 PWM 频率 */
#define TEMPERATURE_CONTROL_PWM_ENABLE 1U /* 旧版 PWM 使能参数 */

static uint8_t TemperatureControlLimitDuty(float dutyPct); /* 对温控输出做旧版托底和最终限幅 */
static uint32_t TemperatureControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs); /* 计算兼容 tick 回绕的时间差 */

/* 计算系统 tick 差值，并兼容 32 位计数回绕。 */
static uint32_t TemperatureControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs)
{
    uint32_t elapsedMs = 0U;

    if (nowTickMs >= lastTickMs)
    {
        /* 正常递增时直接相减，避免引入额外状态。 */
        elapsedMs = nowTickMs - lastTickMs;
    }
    else
    {
        /* 发生回绕时按无符号计数器全范围补偿，防止 delta time 变成负值。 */
        elapsedMs = (0xFFFFFFFFU - lastTickMs) + nowTickMs + 1U;
    }

    return elapsedMs;
}

/* 对温控输出占空比做旧版电流托底和最终限幅。 */
static uint8_t TemperatureControlLimitDuty(float dutyPct)
{
    float finalDutyPct = dutyPct;

    if (DCDC_Current_IN > TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_HIGH_A)
    {
        /* 输入电流接近高负载区时，沿用旧逻辑把最低占空比抬到 70%。 */
        if (finalDutyPct < TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_HIGH_PCT)
        {
            finalDutyPct = TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_HIGH_PCT;
        }
    }
    else if (DCDC_Current_IN > TEMPERATURE_CONTROL_INPUT_FORCE_CURRENT_MID_A)
    {
        /* 输入电流进入中负载区时，沿用旧逻辑把最低占空比抬到 30%。 */
        if (finalDutyPct < TEMPERATURE_CONTROL_INPUT_FORCE_DUTY_MID_PCT)
        {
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
        /* 输出电流较高时，沿用旧逻辑把占空比最低抬到 80%。 */
        finalDutyPct = TEMPERATURE_CONTROL_OUTPUT_FORCE_DUTY_HIGH_PCT;
    }

    if (finalDutyPct > TEMPERATURE_CONTROL_DUTY_MAX_PCT)
    {
        /* 最终钳位到硬件允许上限，防止 PWM 写入非法值。 */
        finalDutyPct = TEMPERATURE_CONTROL_DUTY_MAX_PCT;
    }
    else if (finalDutyPct < TEMPERATURE_CONTROL_DUTY_MIN_PCT)
    {
        /* 负占空比没有物理意义，统一压回 0。 */
        finalDutyPct = TEMPERATURE_CONTROL_DUTY_MIN_PCT;
    }
    else
    {
        /* 占空比在合法范围内时不做额外处理。 */
    }

    return (uint8_t)finalDutyPct;
}

/* 初始化温控运行态，恢复旧版 temp_pid_Init() 的行为。 */
void TemperatureControlInit(TemperatureControlState *state)
{
    if (state == NULL)
    {
        /* 空指针说明调用方上下文异常，直接返回避免破坏外部状态。 */
        return;
    }

    /* 启动阶段需要把 PID 历史状态清空，避免继承上一轮运行的积分残留。 */
    state->setTempC = (float)PileTargetTempterature;
    state->actualTempC = 0.0f;
    state->errorC = 0.0f;
    state->lastErrorC = 0.0f;
    state->integralValue = 0.0f;
    state->lastTickMs = 0U;
    state->dutyPct = 0U;
}

/* 执行一次温控步进，恢复旧版 temp_control() 的控制行为。 */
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
        /* 空指针输入时无法继续执行温控，返回 0 表示本轮无有效输出。 */
        return 0U;
    }

    nowTickMs = HAL_GetTick();
    state->actualTempC = currentTempC;
    state->setTempC = (float)PileTargetTempterature;

    if (state->lastTickMs != 0U)
    {
        /* 非首次执行时按真实周期计算时间差，避免积分和微分漂移。 */
        elapsedMs = TemperatureControlGetElapsedMs(nowTickMs, state->lastTickMs);
        deltaTimeS = ((float)elapsedMs) / 1000.0f;
    }

    if (deltaTimeS <= 0.0f)
    {
        /* 避免异常时间差导致积分和微分除零。 */
        deltaTimeS = TEMPERATURE_CONTROL_DEFAULT_DT_S;
    }

    state->errorC = currentTempC - state->setTempC;

    if (state->lastTickMs == 0U)
    {
        /* 首次执行时把上一误差对齐到当前误差，避免微分项首拍突变。 */
        state->lastErrorC = state->errorC;
    }

    /* 比例项沿用旧版 Kp。 */
    proportionalTerm = TEMPERATURE_CONTROL_KP * state->errorC;

    /* 先累加积分，再做上下限约束，防止长时间偏差把输出顶死。 */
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
        /* 积分值在安全范围内时保持原值，避免破坏调节连续性。 */
    }

    /* 积分项沿用旧版 Ki。 */
    integralTerm = TEMPERATURE_CONTROL_KI * state->integralValue;

    if ((deltaTimeS > 0.0f) && (state->lastErrorC != state->errorC))
    {
        /* 只有误差真实变化时才计算微分，减少高频抖动对输出的放大。 */
        derivativeValue = (state->errorC - state->lastErrorC) / deltaTimeS;
    }

    /* 微分项沿用旧版 Kd。 */
    derivativeTerm = TEMPERATURE_CONTROL_KD * derivativeValue;

    /* 基础偏置沿用旧实现，用来保证接近目标温度时风扇仍能维持基础散热。 */
    outputDutyPct = proportionalTerm + integralTerm + derivativeTerm + TEMPERATURE_CONTROL_BASE_OFFSET;

    if (outputDutyPct < 0.0f)
    {
        /* 旧版 temp_control() 在进入 limit_duty() 前先做一次 0 下限保护。 */
        outputDutyPct = 0.0f;
    }

    state->dutyPct = TemperatureControlLimitDuty(outputDutyPct);
    state->lastErrorC = state->errorC;
    state->lastTickMs = nowTickMs;

    /* 当前阶段保持模块内部直接下发 PWM，避免 sys_ctrl.c 再关心温控细节。 */
    PWM_SETState(PWM_FAN_ctrl1, TEMPERATURE_CONTROL_PWM_FREQ_HZ, state->dutyPct, TEMPERATURE_CONTROL_PWM_ENABLE);

    return state->dutyPct;
}
