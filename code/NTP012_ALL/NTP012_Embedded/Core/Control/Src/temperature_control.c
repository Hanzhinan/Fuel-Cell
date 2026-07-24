#include "temperature_control.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "tim.h"
#include "param_store.h"

/**
 * @file temperature_control.c
 * @brief 温控模块实现，负责期望温度参数、平滑温控计算和风扇 PWM 输出。
 *
 * 调用关系：
 * 1. 系统进入启动阶段时调用 TemperatureControlInit() 清空温控历史状态并加载在线参数目标温度。
 * 2. 运行/报警阶段周期调用 TemperatureControlStep()，根据当前电堆温度计算风扇占空比。
 * 3. 其他模块需要手动设置风扇时调用 TempCtrlSetFanDuty()，不要直接写 TIM1 CCR。
 *
 * 注意：本文件只控制风扇 PWM，不参与电堆温度保护；温度保护仍由 sys_prot.c 负责。
 */

#define TEMP_CTRL_DT_S 0.1f           /* 首次执行或 tick 异常时使用的默认周期，单位 s。 */
#define TEMP_CTRL_DUTY_MIN_PCT 0.0f   /* 风扇占空比下限，单位百分比。 */
#define TEMP_CTRL_DUTY_MAX_PCT 100.0f /* 风扇占空比上限，单位百分比。 */
#define TEMP_FAN_DUTY_MAX_PCT 100U    /* 风扇逻辑占空比整数上限，用于 CCR 换算。 */

#define TEMP_LEAD_GAP_C 3.0f         /* 提前介入温差：目标温度前 3degC 开始轻微加风。 */
#define TEMP_KP 12.0f                /* 温度提前量增益，温度越接近目标占空比越高。 */
#define TEMP_KI 0.45f                /* 小积分增益，用于补偿长期偏差，避免风扇长期不足。 */
#define TEMP_RATE_K 4.0f             /* 温升速度前馈增益，温升越快越提前加风。 */
#define TEMP_BASE_PCT 8.0f           /* 介入后的基础占空比，避免接近目标时风扇完全不转。 */
#define TEMP_I_HIGH_LIMIT 20.0f      /* 积分上限，避免长期高温把输出顶满。 */
#define TEMP_I_LOW_LIMIT -8.0f       /* 积分下限，低温时允许积分降低占空比。 */
#define TEMP_RATE_ALPHA 0.25f        /* 温升速度滤波系数，降低 ADC 小数抖动带来的风扇抖动。 */
#define TEMP_RATE_MAX_C_PER_MIN 8.0f /* 温升速度上限，避免单点毛刺导致风扇猛增。 */
#define TEMP_IN_HIGH_A 13.0f         /* 输入电流高负载托底阈值，单位 A。 */
#define TEMP_IN_MID_A 8.0f           /* 输入电流中负载托底阈值，单位 A。 */
#define TEMP_OUT_HIGH_A 5.5f         /* 输出电流高负载托底阈值，单位 A。 */
#define TEMP_IN_HIGH_DUTY_PCT 45.0f  /* 输入高负载风扇占空比下限，单位百分比。 */
#define TEMP_IN_MID_DUTY_PCT 20.0f   /* 输入中负载风扇占空比下限，单位百分比。 */
#define TEMP_OUT_HIGH_DUTY_PCT 50.0f /* 输出高负载风扇占空比下限，单位百分比。 */
#define TEMP_UP_RATE_PCT_PER_S 30U   /* 占空比上升限速，单位百分比每秒。 */
#define TEMP_DOWN_RATE_PCT_PER_S 12U /* 占空比下降限速，单位百分比每秒。 */
#define TEMP_SLEW_MAX_DT_MS 500U     /* 限速最大计算周期，防止长时间停顿后一次跳变过大。 */

uint16_t FAN_Duty_Data = 0U;                               /* 当前风扇 PWM 命令占空比缓存，供 UI、诊断和状态镜像读取。 */

/**
 * @brief 计算兼容 HAL tick 回绕的时间差。
 * @param nowTickMs 当前 HAL tick，单位 ms。
 * @param lastTickMs 上一次 HAL tick，单位 ms。
 * @return 两次 tick 的间隔，单位 ms。
 * @note HAL tick 为 32 位递增计数，发生回绕时按无符号范围补偿，避免温控周期变成负数。
 */
static uint32_t TempElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs);

/**
 * @brief 将浮点占空比限制到风扇允许范围。
 * @param dutyPct 待限制的占空比，单位百分比。
 * @return 限幅后的风扇占空比，单位百分比。
 * @note 所有算法输出最终都经过这里，防止非法 PWM 比较值。
 */
static uint8_t TempClampDuty(float dutyPct);

/**
 * @brief 按负载托底规则限制风扇占空比。
 * @param dutyPct 温控原始输出占空比，单位百分比。
 * @return 限幅后的占空比，单位百分比。
 * @note 托底值配合占空比限速使用，避免负载变化时风扇声音突变。
 */
static uint8_t TempLoadLimit(float dutyPct);

/**
 * @brief 对温控输出占空比做变化率限制。
 * @param currentDutyPct 当前占空比，单位百分比。
 * @param targetDutyPct 目标占空比，单位百分比。
 * @param elapsedMs 本次计算间隔，单位 ms。
 * @return 限速后的占空比，单位百分比。
 * @note 限制每次变化幅度，避免温升毛刺或负载托底让风扇声音突变。
 */
static uint8_t TempSlewDuty(uint8_t currentDutyPct, uint8_t targetDutyPct, uint32_t elapsedMs);

/**
 * @brief 下发风扇逻辑占空比。
 * @param dutyPct 风扇逻辑占空比，单位百分比。
 * @return 无。
 * @note 当前风扇 0% 也不能停止 PWM，否则硬件默认电平会让风扇全速。
 */
void TempCtrlSetFanDuty(uint16_t dutyPct);

/**
 * @brief 执行平滑温控计算。
 * @param state 温控状态对象，不能为 NULL。
 * @param currentTempC 当前电堆温度，单位 degC。
 * @return 本次风扇占空比，单位百分比。
 * @note 算法用温度提前量、温升速度前馈和占空比限速，减少风扇突变。
 */
static uint8_t TempStep(TemperatureControlState *state, float currentTempC);

static uint32_t TempElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs)
{
    uint32_t elapsedMs = 0U;

    if (nowTickMs >= lastTickMs)
    {
        /* 正常递增时直接相减，保持温控周期和 HAL tick 一致。 */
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

static uint8_t TempLoadLimit(float dutyPct)
{
    float finalDutyPct = dutyPct;

    if (DCDC_Current_IN > TEMP_IN_HIGH_A)
    {
        if (finalDutyPct < TEMP_IN_HIGH_DUTY_PCT)
        {
            /* 高输入负载仍做托底，并交给限速函数平滑爬升。 */
            finalDutyPct = TEMP_IN_HIGH_DUTY_PCT;
        }
    }
    else if (DCDC_Current_IN > TEMP_IN_MID_A)
    {
        if (finalDutyPct < TEMP_IN_MID_DUTY_PCT)
        {
            /* 中等输入负载只给较小托底，避免低温时风扇突然升到较高占空比。 */
            finalDutyPct = TEMP_IN_MID_DUTY_PCT;
        }
    }
    else
    {
        /* 低负载时完全由温度提前量和温升速度决定风扇输出。 */
    }

    if ((DCDC_Current_OUT > TEMP_OUT_HIGH_A) &&
        (finalDutyPct < TEMP_OUT_HIGH_DUTY_PCT))
    {
        /* 输出侧高负载也保留托底，但通过限速输出，避免风扇声音突然变大。 */
        finalDutyPct = TEMP_OUT_HIGH_DUTY_PCT;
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
    else if (safeElapsedMs > TEMP_SLEW_MAX_DT_MS)
    {
        /* 长时间停顿后限制计算周期，防止恢复调用时占空比一次跳太多。 */
        safeElapsedMs = TEMP_SLEW_MAX_DT_MS;
    }
    else
    {
        /* 正常周期直接参与限速计算。 */
    }

    if (targetDutyPct > currentDutyPct)
    {
        stepPct = ((uint32_t)TEMP_UP_RATE_PCT_PER_S * safeElapsedMs) / 1000U;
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
        stepPct = ((uint32_t)TEMP_DOWN_RATE_PCT_PER_S * safeElapsedMs) / 1000U;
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
 * @brief 初始化温控状态。
 * @param state 温控状态对象，不能为 NULL。
 * @return 无。
 * @note 状态机进入启动阶段时调用，目标温度从 Param 当前缓存同步一次，不在运行中反复重读。
 */
void TemperatureControlInit(TemperatureControlState *state)
{
    const ParamData *param = ParamGetAll();
    uint16_t targetTemp10x = kParamDefault.targetTemp10x; /* 参数表异常时使用默认 28.0degC 兜底。 */

    if (state == NULL)
    {
        /* 调用方传入空指针时不能初始化温控状态，直接返回避免破坏外部内存。 */
        return;
    }

    if (param != NULL)
    {
        /* 只在温控初始化时读取目标温度，避免运行过程中参数抖动直接扰动风扇。 */
        targetTemp10x = param->targetTemp10x;
    }

    /* 启动阶段清空温控历史量，并加载当前目标温度，避免运行态反复读取参数。 */
    state->setTempC = ((float)targetTemp10x) * 0.1f;
    state->actualTempC = 0.0f;
    state->lastTempC = 0.0f;
    state->errorC = 0.0f;
    state->lastErrorC = 0.0f;
    state->integralValue = 0.0f;
    state->rateCPerMin = 0.0f;
    state->lastTickMs = 0U;
    /* 从当前风扇命令开始限速，避免启动阶段 30% 风扇被第一拍温控突然拉低。 */
    state->dutyPct = (FAN_Duty_Data > TEMP_FAN_DUTY_MAX_PCT) ? TEMP_FAN_DUTY_MAX_PCT : (uint8_t)FAN_Duty_Data;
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

    return TempStep(state, currentTempC);
}

static uint8_t TempStep(TemperatureControlState *state, float currentTempC)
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
        /* 使用实际周期，保证温升速度和积分不会被任务周期抖动放大。 */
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
    leadStartTempC = state->setTempC - TEMP_LEAD_GAP_C;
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
        else if (rawRateCPerMin > TEMP_RATE_MAX_C_PER_MIN)
        {
            /* 单点温度毛刺会让温升速度很大，先限幅再滤波。 */
            rawRateCPerMin = TEMP_RATE_MAX_C_PER_MIN;
        }
        else
        {
            /* 温升速度处于可接受范围，直接进入滤波。 */
        }

        state->rateCPerMin = ((1.0f - TEMP_RATE_ALPHA) * state->rateCPerMin) +
                             (TEMP_RATE_ALPHA * rawRateCPerMin);
    }

    state->errorC = realErrorC;
    state->integralValue += realErrorC * deltaTimeS;
    if (state->integralValue > TEMP_I_HIGH_LIMIT)
    {
        /* 积分只做长期修正，不允许长期高温把风扇直接顶满。 */
        state->integralValue = TEMP_I_HIGH_LIMIT;
    }
    else if (state->integralValue < TEMP_I_LOW_LIMIT)
    {
        /* 低于目标温度时允许积分减小输出，但不能无限反向积累。 */
        state->integralValue = TEMP_I_LOW_LIMIT;
    }
    else
    {
        /* 积分在安全范围内，无需干预。 */
    }

    if ((leadErrorC > 0.0f) || (state->rateCPerMin > 0.0f))
    {
        /* 只要接近目标或温度正在上升，就给一个很小基础占空比，避免等到目标点才突然启动。 */
        dutyPct = TEMP_BASE_PCT;
    }

    dutyPct += (TEMP_KP * leadErrorC);
    dutyPct += (TEMP_KI * state->integralValue);
    dutyPct += (TEMP_RATE_K * state->rateCPerMin);

    if (dutyPct < 0.0f)
    {
        /* 积分可能为负，最终输出不能小于 0。 */
        dutyPct = 0.0f;
    }

    targetDutyPct = TempLoadLimit(dutyPct);
    state->dutyPct = TempSlewDuty(state->dutyPct, targetDutyPct, elapsedMs);
    state->lastErrorC = state->errorC;
    state->lastTempC = currentTempC;
    state->lastTickMs = nowTickMs;

    /* 温控模块统一下发 PWM，调用方不用关心具体算法细节。 */
    TempCtrlSetFanDuty(state->dutyPct);

    return state->dutyPct;
}
