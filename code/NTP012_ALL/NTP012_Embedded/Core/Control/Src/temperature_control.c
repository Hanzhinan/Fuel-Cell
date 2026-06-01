#include "temperature_control.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "tim.h"

/**
 * @file temperature_control.c
 * @brief 温控模块实现，负责期望温度参数、风扇 PID 计算和风扇 PWM 输出。
 *
 * 调用关系：
 * 1. 系统进入启动阶段时调用 TemperatureControlInit() 清空 PID 历史状态并加载固定目标温度。
 * 2. 运行/报警阶段周期调用 TemperatureControlStep()，根据当前电堆温度计算风扇占空比。
 * 3. 其他模块需要手动设置风扇时调用 TempCtrlSetFanDuty()，不要直接写 TIM1 CCR。
 *
 * 注意：本文件只控制风扇 PWM，不参与电堆温度保护；温度保护仍由 sys_prot.c 负责。
 */

#define TEMP_CTRL_DT_S 0.1f          /* 首次执行或 tick 异常时使用的默认周期，单位 s。 */
#define TEMP_CTRL_DUTY_MIN_PCT 0.0f  /* 风扇占空比下限，单位百分比。 */
#define TEMP_CTRL_DUTY_MAX_PCT 100.0f /* 风扇占空比上限，单位百分比。 */
#define TEMP_FAN_DUTY_MAX_PCT 100U   /* 风扇逻辑占空比整数上限，用于 CCR 换算。 */

#define TEMP_OLD_KP 8.0f                   /* 旧 PID 比例系数，保留用于一键回退。 */
#define TEMP_OLD_KI 0.3f                   /* 旧 PID 积分系数，保留用于一键回退。 */
#define TEMP_OLD_KD 5.0f                   /* 旧 PID 微分系数，保留用于一键回退。 */
#define TEMP_OLD_BASE_PCT 36.0f            /* 旧 PID 基础占空比偏置，保留用于一键回退。 */
#define TEMP_OLD_I_HIGH_LIMIT 60.0f        /* 旧 PID 积分输出上限分子，避免积分过大。 */
#define TEMP_OLD_I_LOW_LIMIT -10.0f        /* 旧 PID 积分输出下限分子，避免反向积分过大。 */
#define TEMP_OLD_IN_HIGH_A 14.0f           /* 旧输入电流高负载托底阈值，单位 A。 */
#define TEMP_OLD_IN_MID_A 8.0f             /* 旧输入电流中负载托底阈值，单位 A。 */
#define TEMP_OLD_OUT_HIGH_A 5.5f           /* 旧输出电流高负载托底阈值，单位 A。 */
#define TEMP_OLD_IN_HIGH_DUTY_PCT 70.0f    /* 旧输入高负载风扇占空比下限，单位百分比。 */
#define TEMP_OLD_IN_MID_DUTY_PCT 30.0f     /* 旧输入中负载风扇占空比下限，单位百分比。 */
#define TEMP_OLD_OUT_HIGH_DUTY_PCT 80.0f   /* 旧输出高负载风扇占空比下限，单位百分比。 */

#define TEMP_NEW_LEAD_GAP_C 3.0f           /* 新算法提前介入温差：目标温度前 3degC 开始轻微加风。 */
#define TEMP_NEW_KP 12.0f                  /* 新算法温度提前量增益，温度越接近目标占空比越高。 */
#define TEMP_NEW_KI 0.45f                  /* 新算法小积分增益，用于补偿长期偏差，避免风扇长期不足。 */
#define TEMP_NEW_RATE_K 4.0f               /* 新算法温升速度前馈增益，温升越快越提前加风。 */
#define TEMP_NEW_BASE_PCT 8.0f             /* 新算法介入后的基础占空比，避免接近目标时风扇完全不转。 */
#define TEMP_NEW_I_HIGH_LIMIT 20.0f        /* 新算法积分上限，避免长期高温把输出顶满。 */
#define TEMP_NEW_I_LOW_LIMIT -8.0f         /* 新算法积分下限，低温时允许积分降低占空比。 */
#define TEMP_NEW_RATE_ALPHA 0.25f          /* 新算法温升速度滤波系数，降低 ADC 小数抖动带来的风扇抖动。 */
#define TEMP_NEW_RATE_MAX_C_PER_MIN 8.0f   /* 新算法温升速度上限，避免单点毛刺导致风扇猛增。 */
#define TEMP_NEW_IN_HIGH_A 13.0f           /* 新输入电流高负载托底阈值，单位 A。 */
#define TEMP_NEW_IN_MID_A 8.0f             /* 新输入电流中负载托底阈值，单位 A。 */
#define TEMP_NEW_OUT_HIGH_A 5.5f           /* 新输出电流高负载托底阈值，单位 A。 */
#define TEMP_NEW_IN_HIGH_DUTY_PCT 45.0f    /* 新输入高负载风扇占空比下限，单位百分比。 */
#define TEMP_NEW_IN_MID_DUTY_PCT 20.0f     /* 新输入中负载风扇占空比下限，单位百分比。 */
#define TEMP_NEW_OUT_HIGH_DUTY_PCT 50.0f   /* 新输出高负载风扇占空比下限，单位百分比。 */
#define TEMP_NEW_UP_RATE_PCT_PER_S 30U     /* 新算法占空比上升限速，单位百分比每秒。 */
#define TEMP_NEW_DOWN_RATE_PCT_PER_S 12U   /* 新算法占空比下降限速，单位百分比每秒。 */
#define TEMP_NEW_SLEW_MAX_DT_MS 500U       /* 新算法限速最大计算周期，防止长时间停顿后一次跳变过大。 */

uint16_t FAN_Duty_Data = 0U;                               /* 当前风扇 PWM 命令占空比缓存，供 UI、诊断和状态镜像读取。 */

/**
 * @brief 计算兼容 HAL tick 回绕的时间差。
 * @param nowTickMs 当前 HAL tick，单位 ms。
 * @param lastTickMs 上一次 HAL tick，单位 ms。
 * @return 两次 tick 的间隔，单位 ms。
 * @note HAL tick 为 32 位递增计数，发生回绕时按无符号范围补偿，避免 PID 周期变成负数。
 */
static uint32_t TempElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs);

/**
 * @brief 将浮点占空比限制到风扇允许范围。
 * @param dutyPct 待限制的占空比，单位百分比。
 * @return 限幅后的风扇占空比，单位百分比。
 * @note 所有算法输出最终都经过这里，防止非法 PWM 比较值。
 */
static uint8_t TempClampDuty(float dutyPct);

#if (TEMP_CTRL_USE_NEW == 0U)
/**
 * @brief 按旧负载托底规则限制风扇占空比。
 * @param dutyPct 旧 PID 原始输出占空比，单位百分比。
 * @return 限幅后的占空比，单位百分比。
 * @note 只用于 TEMP_CTRL_USE_NEW=0 的回退路径，保证旧行为仍可恢复。
 */
static uint8_t TempLimitOld(float dutyPct);
#else
/**
 * @brief 按新负载托底规则限制风扇占空比。
 * @param dutyPct 新温控原始输出占空比，单位百分比。
 * @return 限幅后的占空比，单位百分比。
 * @note 新托底值低于旧算法，并配合占空比限速，减少风扇突大突小。
 */
static uint8_t TempLimitNew(float dutyPct);

/**
 * @brief 对新算法输出占空比做变化率限制。
 * @param currentDutyPct 当前占空比，单位百分比。
 * @param targetDutyPct 目标占空比，单位百分比。
 * @param elapsedMs 本次计算间隔，单位 ms。
 * @return 限速后的占空比，单位百分比。
 * @note 限制每次变化幅度，避免温升毛刺或负载托底让风扇声音突变。
 */
static uint8_t TempSlewDuty(uint8_t currentDutyPct, uint8_t targetDutyPct, uint32_t elapsedMs);
#endif

/**
 * @brief 下发风扇逻辑占空比。
 * @param dutyPct 风扇逻辑占空比，单位百分比。
 * @return 无。
 * @note 当前风扇 0% 也不能停止 PWM，否则硬件默认电平会让风扇全速。
 */
void TempCtrlSetFanDuty(uint16_t dutyPct);

#if (TEMP_CTRL_USE_NEW == 0U)
/**
 * @brief 执行旧 PID 温控计算。
 * @param state 温控状态对象，不能为 NULL。
 * @param currentTempC 当前电堆温度，单位 degC。
 * @return 本次风扇占空比，单位百分比。
 * @note 该函数保留旧逻辑，只有 TEMP_CTRL_USE_NEW=0 时参与编译。
 */
static uint8_t TempStepOld(TemperatureControlState *state, float currentTempC);
#else
/**
 * @brief 执行新平滑温控计算。
 * @param state 温控状态对象，不能为 NULL。
 * @param currentTempC 当前电堆温度，单位 degC。
 * @return 本次风扇占空比，单位百分比。
 * @note 新算法用温度提前量、温升速度前馈和占空比限速，减少风扇突变。
 */
static uint8_t TempStepNew(TemperatureControlState *state, float currentTempC);
#endif

static uint32_t TempElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs)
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

static uint8_t TempClampDuty(float dutyPct)
{
    float finalDutyPct = dutyPct;

    if (finalDutyPct > TEMP_CTRL_DUTY_MAX_PCT)
    {
        /* 最终钳位到硬件允许上限，防止异常算法输出写入非法 PWM。 */
        finalDutyPct = TEMP_CTRL_DUTY_MAX_PCT;
    }
    else if (finalDutyPct < TEMP_CTRL_DUTY_MIN_PCT)
    {
        /* 负占空比没有硬件意义，统一压到 0。 */
        finalDutyPct = TEMP_CTRL_DUTY_MIN_PCT;
    }
    else
    {
        /* 占空比已经在合法范围内，无需额外处理。 */
    }

    return (uint8_t)(finalDutyPct + 0.5f);
}

#if (TEMP_CTRL_USE_NEW == 0U)
static uint8_t TempLimitOld(float dutyPct)
{
    float finalDutyPct = dutyPct;

    if (DCDC_Current_IN > TEMP_OLD_IN_HIGH_A)
    {
        if (finalDutyPct < TEMP_OLD_IN_HIGH_DUTY_PCT)
        {
            /* 旧算法输入电流接近上限时提高风扇下限，保持旧版本散热策略。 */
            finalDutyPct = TEMP_OLD_IN_HIGH_DUTY_PCT;
        }
    }
    else if (DCDC_Current_IN > TEMP_OLD_IN_MID_A)
    {
        if (finalDutyPct < TEMP_OLD_IN_MID_DUTY_PCT)
        {
            /* 旧算法中等输入负载托底，保持旧版本占空比下限。 */
            finalDutyPct = TEMP_OLD_IN_MID_DUTY_PCT;
        }
    }
    else
    {
        /* 输入电流未达到托底阈值时，保持 PID 原始输出。 */
    }

    if ((DCDC_Current_OUT > TEMP_OLD_OUT_HIGH_A) &&
        (finalDutyPct < TEMP_OLD_OUT_HIGH_DUTY_PCT))
    {
        /* 旧算法输出侧高负载托底，保持旧版本母线侧散热策略。 */
        finalDutyPct = TEMP_OLD_OUT_HIGH_DUTY_PCT;
    }

    return TempClampDuty(finalDutyPct);
}
#endif

#if (TEMP_CTRL_USE_NEW != 0U)
static uint8_t TempLimitNew(float dutyPct)
{
    float finalDutyPct = dutyPct;

    if (DCDC_Current_IN > TEMP_NEW_IN_HIGH_A)
    {
        if (finalDutyPct < TEMP_NEW_IN_HIGH_DUTY_PCT)
        {
            /* 新算法高输入负载仍做托底，但托底值降低，并交给限速函数平滑爬升。 */
            finalDutyPct = TEMP_NEW_IN_HIGH_DUTY_PCT;
        }
    }
    else if (DCDC_Current_IN > TEMP_NEW_IN_MID_A)
    {
        if (finalDutyPct < TEMP_NEW_IN_MID_DUTY_PCT)
        {
            /* 中等输入负载只给较小托底，避免低温时风扇突然升到较高占空比。 */
            finalDutyPct = TEMP_NEW_IN_MID_DUTY_PCT;
        }
    }
    else
    {
        /* 低负载时完全由温度提前量和温升速度决定风扇输出。 */
    }

    if ((DCDC_Current_OUT > TEMP_NEW_OUT_HIGH_A) &&
        (finalDutyPct < TEMP_NEW_OUT_HIGH_DUTY_PCT))
    {
        /* 输出侧高负载也保留托底，但通过限速输出，避免风扇声音突然变大。 */
        finalDutyPct = TEMP_NEW_OUT_HIGH_DUTY_PCT;
    }

    return TempClampDuty(finalDutyPct);
}

static uint8_t TempSlewDuty(uint8_t currentDutyPct, uint8_t targetDutyPct, uint32_t elapsedMs)
{
    uint8_t limitedDutyPct = currentDutyPct;
    uint32_t safeElapsedMs = elapsedMs;
    uint32_t stepPct = 0U;

    if (safeElapsedMs == 0U)
    {
        /* 同一 tick 内重复调用时仍允许最小 1% 调整，避免目标长期无法靠近。 */
        safeElapsedMs = (uint32_t)(TEMP_CTRL_DT_S * 1000.0f);
    }
    else if (safeElapsedMs > TEMP_NEW_SLEW_MAX_DT_MS)
    {
        /* 长时间停顿后限制计算周期，防止恢复调用时占空比一次跳太多。 */
        safeElapsedMs = TEMP_NEW_SLEW_MAX_DT_MS;
    }
    else
    {
        /* 正常周期直接参与限速计算。 */
    }

    if (targetDutyPct > currentDutyPct)
    {
        stepPct = ((uint32_t)TEMP_NEW_UP_RATE_PCT_PER_S * safeElapsedMs) / 1000U;
        if (stepPct == 0U)
        {
            stepPct = 1U;
        }

        if (((uint32_t)currentDutyPct + stepPct) < (uint32_t)targetDutyPct)
        {
            limitedDutyPct = (uint8_t)((uint32_t)currentDutyPct + stepPct);
        }
        else
        {
            limitedDutyPct = targetDutyPct;
        }
    }
    else if (targetDutyPct < currentDutyPct)
    {
        stepPct = ((uint32_t)TEMP_NEW_DOWN_RATE_PCT_PER_S * safeElapsedMs) / 1000U;
        if (stepPct == 0U)
        {
            stepPct = 1U;
        }

        if ((uint32_t)currentDutyPct > ((uint32_t)targetDutyPct + stepPct))
        {
            limitedDutyPct = (uint8_t)((uint32_t)currentDutyPct - stepPct);
        }
        else
        {
            limitedDutyPct = targetDutyPct;
        }
    }
    else
    {
        /* 目标值未变化时保持当前占空比，避免无意义重复写 PWM。 */
    }

    return limitedDutyPct;
}
#endif

/**
 * @brief 下发风扇逻辑占空比。
 * @param dutyPct 风扇逻辑占空比，单位百分比；0 表示停风扇，100 表示全速。
 * @return 无。
 * @note 当前硬件停止 PWM 后会进入全速，所以 0% 也保持 TIM1_CH1 PWM 运行并写 0 比较值。
 */
void TempCtrlSetFanDuty(uint16_t dutyPct)
{
    uint16_t safeDutyPct = dutyPct;
    uint32_t reloadValue = 0U;
    uint32_t compareValue = 0U;

    if (safeDutyPct > TEMP_FAN_DUTY_MAX_PCT)
    {
        /* 防御异常调用值，避免写入超过 ARR 的比较值。 */
        safeDutyPct = TEMP_FAN_DUTY_MAX_PCT;
    }

    reloadValue = __HAL_TIM_GET_AUTORELOAD(&htim1);
    compareValue = ((reloadValue + 1U) * (uint32_t)safeDutyPct) / TEMP_FAN_DUTY_MAX_PCT;
    FAN_Duty_Data = (uint16_t)safeDutyPct;
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, compareValue);
    /* 不能用 HAL_TIM_PWM_Stop() 表示 0%：停 PWM 后引脚默认电平会让风扇全速。 */
    (void)HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
}

/**
 * @brief 初始化温控 PID 状态。
 * @param state 温控状态对象，不能为 NULL。
 * @return 无。
 * @note 状态机进入启动阶段时调用，目标温度固定从 TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C 同步一次。
 */
void TemperatureControlInit(TemperatureControlState *state)
{
    if (state == NULL)
    {
        /* 调用方传入空指针时不能初始化 PID 状态，直接返回避免破坏外部内存。 */
        return;
    }

    /* 启动阶段清空 PID 历史量，并加载固定目标温度，避免运行态反复读取参数。 */
    state->setTempC = (float)TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C;
    state->actualTempC = 0.0f;
    state->lastTempC = 0.0f;
    state->errorC = 0.0f;
    state->lastErrorC = 0.0f;
    state->integralValue = 0.0f;
    state->rateCPerMin = 0.0f;
    state->lastTickMs = 0U;
#if (TEMP_CTRL_USE_NEW != 0U)
    /* 新算法从当前风扇命令开始限速，避免启动阶段 30% 风扇被第一拍温控突然拉低。 */
    state->dutyPct = (FAN_Duty_Data > TEMP_FAN_DUTY_MAX_PCT) ? TEMP_FAN_DUTY_MAX_PCT : (uint8_t)FAN_Duty_Data;
#else
    /* 旧算法保持原初始化行为，确保一键回退时状态起点不变化。 */
    state->dutyPct = 0U;
#endif
}

/**
 * @brief 执行一次温控计算并输出风扇 PWM。
 * @param state 温控状态对象，不能为 NULL。
 * @param currentTempC 当前电堆温度，单位 degC。
 * @return 本次风扇占空比，单位百分比；state 为 NULL 时返回 0。
 * @note 本函数只使用 state 内保存的目标温度，避免固定目标参数在运行态被反复读取。
 */
uint8_t TemperatureControlStep(TemperatureControlState *state, float currentTempC)
{
    if (state == NULL)
    {
        /* 无状态对象时不能安全计算温控，返回 0 表示本次没有有效输出。 */
        return 0U;
    }

#if (TEMP_CTRL_USE_NEW != 0U)
    return TempStepNew(state, currentTempC);
#else
    return TempStepOld(state, currentTempC);
#endif
}

#if (TEMP_CTRL_USE_NEW == 0U)
static uint8_t TempStepOld(TemperatureControlState *state, float currentTempC)
{
    uint32_t nowTickMs = 0U;
    uint32_t elapsedMs = 0U;
    float deltaTimeS = TEMP_CTRL_DT_S;
    float proportionalTerm = 0.0f;
    float integralTerm = 0.0f;
    float derivativeTerm = 0.0f;
    float derivativeValue = 0.0f;
    float outputDutyPct = 0.0f;
    float integralHighLimit = 0.0f;
    float integralLowLimit = 0.0f;

    nowTickMs = HAL_GetTick();
    state->actualTempC = currentTempC;

    if (state->lastTickMs != 0U)
    {
        /* 非首次执行时使用实际周期，避免积分和微分项随任务抖动而明显失真。 */
        elapsedMs = TempElapsedMs(nowTickMs, state->lastTickMs);
        deltaTimeS = ((float)elapsedMs) / 1000.0f;
    }

    if (deltaTimeS <= 0.0f)
    {
        /* tick 异常或同一 tick 内重复调用时使用默认周期，避免后续微分除以 0。 */
        deltaTimeS = TEMP_CTRL_DT_S;
    }

    state->errorC = currentTempC - state->setTempC;

    if (state->lastTickMs == 0U)
    {
        /* 首次执行时把上一拍误差对齐到当前误差，避免微分项产生启动尖峰。 */
        state->lastErrorC = state->errorC;
    }

    proportionalTerm = TEMP_OLD_KP * state->errorC;

    /* 积分项用于补偿长期温差，后面会做上下限钳位，防止积分饱和。 */
    state->integralValue += state->errorC * deltaTimeS;
    integralHighLimit = TEMP_OLD_I_HIGH_LIMIT / TEMP_OLD_KI;
    integralLowLimit = TEMP_OLD_I_LOW_LIMIT / TEMP_OLD_KI;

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

    integralTerm = TEMP_OLD_KI * state->integralValue;

    if ((deltaTimeS > 0.0f) && (state->lastErrorC != state->errorC))
    {
        /* 只有误差变化时才计算微分，减少温度采样轻微抖动导致的输出放大。 */
        derivativeValue = (state->errorC - state->lastErrorC) / deltaTimeS;
    }

    derivativeTerm = TEMP_OLD_KD * derivativeValue;

    /* 基础偏置沿用旧逻辑，保证接近目标温度时风扇仍保留基础散热能力。 */
    outputDutyPct = proportionalTerm + integralTerm + derivativeTerm + TEMP_OLD_BASE_PCT;

    if (outputDutyPct < 0.0f)
    {
        /* 进入托底和限幅前先压到 0，避免负值影响后续占空比判断。 */
        outputDutyPct = 0.0f;
    }

    state->dutyPct = TempLimitOld(outputDutyPct);
    state->lastErrorC = state->errorC;
    state->lastTickMs = nowTickMs;

    /* 温控模块直接下发风扇 PWM，调用方只需要按周期提供当前温度。 */
    TempCtrlSetFanDuty(state->dutyPct);

    return state->dutyPct;
}
#endif

#if (TEMP_CTRL_USE_NEW != 0U)
static uint8_t TempStepNew(TemperatureControlState *state, float currentTempC)
{
    uint32_t nowTickMs = 0U;
    uint32_t elapsedMs = (uint32_t)(TEMP_CTRL_DT_S * 1000.0f);
    float deltaTimeS = TEMP_CTRL_DT_S;
    float leadStartTempC = 0.0f;
    float leadErrorC = 0.0f;
    float realErrorC = 0.0f;
    float rawRateCPerMin = 0.0f;
    float dutyPct = 0.0f;
    uint8_t targetDutyPct = 0U;

    nowTickMs = HAL_GetTick();
    state->actualTempC = currentTempC;

    if (state->lastTickMs != 0U)
    {
        /* 新算法也使用实际周期，保证温升速度和积分不会被任务周期抖动放大。 */
        elapsedMs = TempElapsedMs(nowTickMs, state->lastTickMs);
        deltaTimeS = ((float)elapsedMs) / 1000.0f;
    }

    if (deltaTimeS <= 0.0f)
    {
        /* 防止异常 tick 造成温升速度除以 0。 */
        deltaTimeS = TEMP_CTRL_DT_S;
        elapsedMs = (uint32_t)(TEMP_CTRL_DT_S * 1000.0f);
    }

    realErrorC = currentTempC - state->setTempC;
    leadStartTempC = state->setTempC - TEMP_NEW_LEAD_GAP_C;
    leadErrorC = currentTempC - leadStartTempC;
    if (leadErrorC < 0.0f)
    {
        /* 离目标温度还很远时，温度项不主动加风；是否加风交给温升速度和负载托底。 */
        leadErrorC = 0.0f;
    }

    if (state->lastTickMs == 0U)
    {
        /* 首次执行没有上一拍温度，不能计算温升速度，先建立基准。 */
        state->lastTempC = currentTempC;
        state->rateCPerMin = 0.0f;
    }
    else
    {
        rawRateCPerMin = ((currentTempC - state->lastTempC) / deltaTimeS) * 60.0f;
        if (rawRateCPerMin < 0.0f)
        {
            /* 温度下降时不提前加风，避免风扇在降温阶段继续被速度项拉高。 */
            rawRateCPerMin = 0.0f;
        }
        else if (rawRateCPerMin > TEMP_NEW_RATE_MAX_C_PER_MIN)
        {
            /* 单点温度毛刺会让温升速度很大，先限幅再滤波。 */
            rawRateCPerMin = TEMP_NEW_RATE_MAX_C_PER_MIN;
        }
        else
        {
            /* 温升速度处于可接受范围，直接进入滤波。 */
        }

        state->rateCPerMin = ((1.0f - TEMP_NEW_RATE_ALPHA) * state->rateCPerMin) +
                             (TEMP_NEW_RATE_ALPHA * rawRateCPerMin);
    }

    state->errorC = realErrorC;
    state->integralValue += realErrorC * deltaTimeS;
    if (state->integralValue > TEMP_NEW_I_HIGH_LIMIT)
    {
        /* 积分只做长期修正，不允许长期高温把风扇直接顶满。 */
        state->integralValue = TEMP_NEW_I_HIGH_LIMIT;
    }
    else if (state->integralValue < TEMP_NEW_I_LOW_LIMIT)
    {
        /* 低于目标温度时允许积分减小输出，但不能无限反向积累。 */
        state->integralValue = TEMP_NEW_I_LOW_LIMIT;
    }
    else
    {
        /* 积分在安全范围内，无需干预。 */
    }

    if ((leadErrorC > 0.0f) || (state->rateCPerMin > 0.0f))
    {
        /* 只要接近目标或温度正在上升，就给一个很小基础占空比，避免等到目标点才突然启动。 */
        dutyPct = TEMP_NEW_BASE_PCT;
    }

    dutyPct += (TEMP_NEW_KP * leadErrorC);
    dutyPct += (TEMP_NEW_KI * state->integralValue);
    dutyPct += (TEMP_NEW_RATE_K * state->rateCPerMin);

    if (dutyPct < 0.0f)
    {
        /* 新算法积分可能为负，最终输出不能小于 0。 */
        dutyPct = 0.0f;
    }

    targetDutyPct = TempLimitNew(dutyPct);
    state->dutyPct = TempSlewDuty(state->dutyPct, targetDutyPct, elapsedMs);
    state->lastErrorC = state->errorC;
    state->lastTempC = currentTempC;
    state->lastTickMs = nowTickMs;

    /* 新算法也统一在温控模块内下发 PWM，调用方不用关心具体算法。 */
    TempCtrlSetFanDuty(state->dutyPct);

    return state->dutyPct;
}
#endif
