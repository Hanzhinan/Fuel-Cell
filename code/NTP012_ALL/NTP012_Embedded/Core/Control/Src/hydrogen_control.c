#include "hydrogen_control.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "dcdc.h"
#include "sys_ctrl.h"

/* 氢控/吹扫模块实现文件。
 * 本文件把旧版 sys_ctrl.c 中的 get_cycle_params()、set_gpio_state()、
 * gpio_control_process()、Test_gpio_control_process()、startBlow()、shutBlow()
 * 抽离为独立模块，但保持原控制策略不变。
 * 典型调用顺序为：
 * 1. 上电初始化后调用 HydrogenControlInit() 一次。
 * 2. 启动阶段周期调用 HydrogenControlStartBlow()。
 * 3. 运行/告警阶段周期调用 HydrogenControlProcess()。
 * 4. 停机阶段周期调用 HydrogenControlShutBlow()。
 * 5. 测试模式吹扫阶段周期调用 HydrogenControlTestProcess()。
 */

#define HYDROGEN_CONTROL_VALVE_OFF 0U /* 吹扫阀关闭状态 */
#define HYDROGEN_CONTROL_VALVE_ON 1U /* 吹扫阀打开状态 */
#define HYDROGEN_CONTROL_INTERVAL_TO_MS 1000U /* 吹扫间隔参数换算到毫秒 */
#define HYDROGEN_CONTROL_TIME_TO_MS 100U /* 吹扫导通时长参数换算到毫秒 */
#define HYDROGEN_CONTROL_START_SWITCH_MS 500U /* 启动吹扫每次翻转的固定周期 */
#define HYDROGEN_CONTROL_SHUTDOWN_OFF_MS 3000U /* 停机吹扫关闭阶段持续时间 */
#define HYDROGEN_CONTROL_SHUTDOWN_ON_MS 500U /* 停机吹扫打开阶段持续时间 */
#define HYDROGEN_CONTROL_START_TOGGLE_FACTOR 2U /* 每个吹扫次数对应两次阀门翻转 */
#define HYDROGEN_CONTROL_START_TOGGLE_OFFSET 1U /* 启动吹扫结束判断的偏移量 */

/* 吹扫周期参数，仅在本模块内部使用。 */
typedef struct
{
    uint32_t offTimeMs; /* 阀门关闭阶段持续时间，单位毫秒 */
    uint32_t onTimeMs;  /* 阀门打开阶段持续时间，单位毫秒 */
} HydrogenCycleParams;

static uint32_t HydrogenControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs); /* 计算兼容 tick 回绕的时间差 */
static HydrogenCycleParams HydrogenControlGetCycleParams(float currentA); /* 根据输入电流获取正常吹扫周期参数 */
static void HydrogenControlSetValveState(HydrogenControlState *state, uint8_t valveState); /* 统一下发氢气输出阀状态 */

/* 计算系统 tick 差值，并兼容 32 位计数回绕。 */
static uint32_t HydrogenControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs)
{
    uint32_t elapsedMs = 0U;

    if (nowTickMs >= lastTickMs)
    {
        /* 正常递增时直接相减，避免引入额外状态。 */
        elapsedMs = nowTickMs - lastTickMs;
    }
    else
    {
        /* 发生回绕时按无符号计数器全范围补偿，防止时间差变成负值。 */
        elapsedMs = (0xFFFFFFFFU - lastTickMs) + nowTickMs + 1U;
    }

    return elapsedMs;
}

/* 根据输入电流选择当前正常吹扫周期。 */
static HydrogenCycleParams HydrogenControlGetCycleParams(float currentA)
{
    HydrogenCycleParams params;

    if (currentA < ((float)Blow_ParaStructure[0].Current * (float)PileNum))
    {
        /* 低电流段沿用第一组吹扫参数。 */
        params.offTimeMs = (uint32_t)Blow_ParaStructure[0].Interval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)Blow_ParaStructure[0].Time * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < ((float)Blow_ParaStructure[1].Current * (float)PileNum))
    {
        /* 第二电流段沿用第二组吹扫参数。 */
        params.offTimeMs = (uint32_t)Blow_ParaStructure[1].Interval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)Blow_ParaStructure[1].Time * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < ((float)Blow_ParaStructure[2].Current * (float)PileNum))
    {
        /* 第三电流段沿用第三组吹扫参数。 */
        params.offTimeMs = (uint32_t)Blow_ParaStructure[2].Interval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)Blow_ParaStructure[2].Time * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < ((float)Blow_ParaStructure[3].Current * (float)PileNum))
    {
        /* 第四电流段沿用第四组吹扫参数。 */
        params.offTimeMs = (uint32_t)Blow_ParaStructure[3].Interval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)Blow_ParaStructure[3].Time * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < ((float)Blow_ParaStructure[4].Current * (float)PileNum))
    {
        /* 第五电流段沿用第五组吹扫参数。 */
        params.offTimeMs = (uint32_t)Blow_ParaStructure[4].Interval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)Blow_ParaStructure[4].Time * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else
    {
        /* 超出已配置电流段时，旧逻辑仍回落到最后一组参数。 */
        params.offTimeMs = (uint32_t)Blow_ParaStructure[4].Interval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)Blow_ParaStructure[4].Time * HYDROGEN_CONTROL_TIME_TO_MS;
    }

    return params;
}

/* 统一下发氢气输出阀状态，并同步运行态里的当前阀门状态。 */
static void HydrogenControlSetValveState(HydrogenControlState *state, uint8_t valveState)
{
    if (state == NULL)
    {
        /* 空指针说明调用方运行态异常，直接返回避免访问非法地址。 */
        return;
    }

    if (valveState != 0U)
    {
        /* 非零统一视为打开阀门，保持旧 set_gpio_state() 行为。 */
        HSD_H2out_ctrl_ENABLE;
        state->valveState = HYDROGEN_CONTROL_VALVE_ON;
    }
    else
    {
        /* 零值统一视为关闭阀门。 */
        HSD_H2out_ctrl_DISABLE;
        state->valveState = HYDROGEN_CONTROL_VALVE_OFF;
    }
}

/* 初始化氢控运行态，恢复旧版静态局部变量的初始状态。 */
void HydrogenControlInit(HydrogenControlState *state)
{
    if (state == NULL)
    {
        /* 空指针说明调用方上下文异常，直接返回避免破坏外部状态。 */
        return;
    }

    /* 只清空运行态，不主动改动阀门硬件输出，保持旧版上电前的行为边界。 */
    state->valveState = HYDROGEN_CONTROL_VALVE_OFF;
    state->processLastSwitchTickMs = 0U;
    state->processFirstRun = 1U;
    state->testLastSwitchTickMs = 0U;
    state->testFirstRun = 1U;
    state->startupLastSwitchTickMs = 0U;
    state->startupFirstRun = 1U;
    state->startupToggleCount = 0U;
    state->shutdownLastSwitchTickMs = 0U;
    state->shutdownFirstRun = 1U;
}

/* 执行一次启动吹扫，恢复旧版 startBlow() 的控制行为。 */
ErrorStatus HydrogenControlStartBlow(HydrogenControlState *state)
{
    uint32_t currentTickMs = 0U;
    uint32_t elapsedMs = 0U;
    uint8_t toggleLimit = 0U;

    if (state == NULL)
    {
        /* 运行态为空时无法继续启动吹扫，维持未完成状态。 */
        return ERROR;
    }

    currentTickMs = HAL_GetTick();

    if (state->startupFirstRun != 0U)
    {
        /* 启动吹扫首次进入时先强制打开阀门，然后等待下一拍开始翻转。 */
        HydrogenControlSetValveState(state, HYDROGEN_CONTROL_VALVE_ON);
        state->startupLastSwitchTickMs = currentTickMs;
        state->startupFirstRun = 0U;
        return ERROR;
    }

    elapsedMs = HydrogenControlGetElapsedMs(currentTickMs, state->startupLastSwitchTickMs);

    if (elapsedMs >= HYDROGEN_CONTROL_START_SWITCH_MS)
    {
        /* 到达固定 500ms 周期后翻转阀门状态，保持旧启动吹扫节拍。 */
        HydrogenControlSetValveState(state, (uint8_t)(state->valveState == 0U));
        state->startupLastSwitchTickMs = currentTickMs;
        state->startupToggleCount++;

        toggleLimit = (uint8_t)((((uint8_t)blowNum) * HYDROGEN_CONTROL_START_TOGGLE_FACTOR) -
                                HYDROGEN_CONTROL_START_TOGGLE_OFFSET);

        if (state->startupToggleCount > toggleLimit)
        {
            /* 达到旧版启动吹扫次数后，复位子流程状态并返回完成。 */
            state->startupToggleCount = 0U;
            state->startupFirstRun = 1U;
            return SUCCESS;
        }
    }

    return ERROR;
}

/* 执行一次运行阶段吹扫调度，恢复旧版 gpio_control_process() 的控制行为。 */
void HydrogenControlProcess(HydrogenControlState *state)
{
    uint32_t currentTickMs = 0U;
    uint32_t elapsedMs = 0U;
    uint32_t requiredDurationMs = 0U;
    HydrogenCycleParams params;

    if (state == NULL)
    {
        /* 运行态为空时无法继续调度，直接返回避免访问非法地址。 */
        return;
    }

    currentTickMs = HAL_GetTick();

    if (state->processFirstRun != 0U)
    {
        /* 正常吹扫首次执行时，沿用旧逻辑先把阀门拉回关闭状态。 */
        HydrogenControlSetValveState(state, HYDROGEN_CONTROL_VALVE_OFF);
        state->processLastSwitchTickMs = currentTickMs;
        state->processFirstRun = 0U;
        return;
    }

    /* 正常吹扫仍沿用旧逻辑，把输入电流同步到中间结构体。 */
    Sys_bronx_data.DC_IN_I_TOTAL_PRO = DCDC_Current_IN;
    params = HydrogenControlGetCycleParams(Sys_bronx_data.DC_IN_I_TOTAL_PRO);

    if (state->valveState != 0U)
    {
        /* 阀门当前打开时，按导通时长计时。 */
        requiredDurationMs = params.onTimeMs;
    }
    else
    {
        /* 阀门当前关闭时，按关闭间隔计时。 */
        requiredDurationMs = params.offTimeMs;
    }

    elapsedMs = HydrogenControlGetElapsedMs(currentTickMs, state->processLastSwitchTickMs);

    if (elapsedMs >= requiredDurationMs)
    {
        /* 达到本段吹扫周期后翻转阀门状态。 */
        HydrogenControlSetValveState(state, (uint8_t)(state->valveState == 0U));
        state->processLastSwitchTickMs = currentTickMs;
    }
}

/* 执行一次停机吹扫调度，恢复旧版 shutBlow() 的控制行为。 */
void HydrogenControlShutBlow(HydrogenControlState *state)
{
    uint32_t currentTickMs = 0U;
    uint32_t elapsedMs = 0U;
    uint32_t requiredDurationMs = 0U;

    if (state == NULL)
    {
        /* 运行态为空时无法继续停机吹扫，直接返回。 */
        return;
    }

    currentTickMs = HAL_GetTick();

    if (state->shutdownFirstRun != 0U)
    {
        /* 停机吹扫首次进入时，沿用旧逻辑先强制打开阀门。 */
        HydrogenControlSetValveState(state, HYDROGEN_CONTROL_VALVE_ON);
        state->shutdownLastSwitchTickMs = currentTickMs;
        state->shutdownFirstRun = 0U;
    }

    if (state->valveState != 0U)
    {
        /* 阀门当前打开时，停机吹扫导通阶段固定 500ms。 */
        requiredDurationMs = HYDROGEN_CONTROL_SHUTDOWN_ON_MS;
    }
    else
    {
        /* 阀门当前关闭时，停机吹扫间隔阶段固定 3000ms。 */
        requiredDurationMs = HYDROGEN_CONTROL_SHUTDOWN_OFF_MS;
    }

    elapsedMs = HydrogenControlGetElapsedMs(currentTickMs, state->shutdownLastSwitchTickMs);

    if (elapsedMs >= requiredDurationMs)
    {
        /* 达到停机吹扫阶段时长后翻转阀门状态。 */
        HydrogenControlSetValveState(state, (uint8_t)(state->valveState == 0U));
        state->shutdownLastSwitchTickMs = currentTickMs;
    }
}

/* 执行一次测试模式吹扫调度，恢复旧版 Test_gpio_control_process() 的控制行为。 */
void HydrogenControlTestProcess(HydrogenControlState *state)
{
    uint32_t currentTickMs = 0U;
    uint32_t elapsedMs = 0U;
    uint32_t requiredDurationMs = 0U;
    HydrogenCycleParams params;

    if (state == NULL)
    {
        /* 运行态为空时无法继续测试吹扫，直接返回。 */
        return;
    }

    currentTickMs = HAL_GetTick();

    if (state->testFirstRun != 0U)
    {
        /* 测试吹扫首次进入时，沿用旧逻辑先把阀门拉回关闭状态。 */
        HydrogenControlSetValveState(state, HYDROGEN_CONTROL_VALVE_OFF);
        state->testLastSwitchTickMs = currentTickMs;
        state->testFirstRun = 0U;
        return;
    }

    params.offTimeMs = (uint32_t)TestBlowInterval * HYDROGEN_CONTROL_INTERVAL_TO_MS;
    params.onTimeMs = (uint32_t)TestBlowTime * HYDROGEN_CONTROL_TIME_TO_MS;

    if (state->valveState != 0U)
    {
        /* 阀门当前打开时，按测试导通时长计时。 */
        requiredDurationMs = params.onTimeMs;
    }
    else
    {
        /* 阀门当前关闭时，按测试间隔时长计时。 */
        requiredDurationMs = params.offTimeMs;
    }

    elapsedMs = HydrogenControlGetElapsedMs(currentTickMs, state->testLastSwitchTickMs);

    if (elapsedMs >= requiredDurationMs)
    {
        /* 达到测试吹扫阶段时长后翻转阀门状态。 */
        HydrogenControlSetValveState(state, (uint8_t)(state->valveState == 0U));
        state->testLastSwitchTickMs = currentTickMs;
    }
}
