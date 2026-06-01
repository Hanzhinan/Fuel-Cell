#include "hydrogen_control.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "dcdc.h"
#include "sys_ctrl.h"

/* 氢控/吹扫模块实现文件。
 * 本文件把旧版 sys_ctrl.c 中的 get_cycle_params()、set_gpio_state()、
 * gpio_control_process()、Test_gpio_control_process()、startBlow()、shutBlow()
 * 抽离为独立模块，并提供 HydrogenControlSetPurgeParams() 作为运行吹扫参数入口。
 * 典型调用顺序为：
 * 1. 上电初始化后可调用 HydrogenControlSetPurgeParams() 设置当前电堆吹扫参数。
 * 2. 上电初始化后调用 HydrogenControlInit() 一次。
 * 3. 启动阶段周期调用 HydrogenControlStartBlow()。
 * 4. 运行/告警阶段周期调用 HydrogenControlProcess()。
 * 5. 停机阶段周期调用 HydrogenControlShutBlow()。
 * 6. UI/诊断通过 HydrogenControlGetPurgeCount() 和 HydrogenControlGetPurgeOpenMs()
 *    读取排氢阀开启次数和累计开启时间。
 */

#define HYDROGEN_CONTROL_VALVE_OFF 0U /* 吹扫阀关闭状态 */
#define HYDROGEN_CONTROL_VALVE_ON 1U /* 吹扫阀打开状态 */
#define HYDROGEN_CONTROL_U32_MAX 0xFFFFFFFFU /* uint32_t 饱和值，用于统计计数防溢出 */
#define HYDROGEN_CONTROL_INTERVAL_TO_MS 1000U /* 吹扫间隔参数换算到毫秒 */
#define HYDROGEN_CONTROL_TIME_TO_MS 100U /* 吹扫导通时长参数换算到毫秒 */
#define HYDROGEN_CONTROL_START_SWITCH_MS 500U /* 启动吹扫每次翻转的固定周期 */
#define HYDROGEN_CONTROL_SHUTDOWN_OFF_MS 3000U /* 停机吹扫关闭阶段持续时间 */
#define HYDROGEN_CONTROL_SHUTDOWN_ON_MS 500U /* 停机吹扫打开阶段持续时间 */
#define HYDROGEN_CONTROL_START_TOGGLE_FACTOR 2U /* 每个吹扫次数对应两次阀门翻转 */
#define HYDROGEN_CONTROL_START_TOGGLE_OFFSET 1U /* 启动吹扫结束判断的偏移量 */

/* 当前实际运行的吹扫参数表，由 HydrogenControlGetCycleParams() 直接读取。
 * 这里就是默认参数；调用 HydrogenControlSetPurgeParams() 后，本表会被整体替换。
 * 每行格式为：{电流上限A, 关阀间隔s, 开阀时间100ms单位}。
 */
static HydrogenPurgeParam gHydrogenControlPurgeParams[HYDROGEN_CONTROL_PURGE_PARAM_COUNT] =
{
    {5U, 30U, 3U},  /* {5A, 30s, 0.3s}：输入电流小于 5A 时使用。 */
    {8U, 30U, 3U},  /* {8A, 30s, 0.3s}：输入电流 5A~8A 时使用。 */
    {10U, 30U, 3U}, /* {10A, 30s, 0.3s}：输入电流 8A~10A 时使用。 */
    {12U, 30U, 3U}, /* {12A, 30s, 0.3s}：输入电流 10A~12A 时使用。 */
    {18U, 30U, 5U}  /* {18A, 30s, 0.5s}：输入电流大于等于 12A 时使用。 */
};

/* 排氢阀当前命令输出状态，用于判断关闭到打开的边沿，避免重复写开时重复计数。 */
static uint8_t gPurgeOutputOn = 0U;

/* 排氢阀累计开启次数，只在关闭到打开的边沿加 1。 */
static uint32_t gPurgeOpenCount = 0U;

/* 排氢阀已经闭合结算的累计开启时间，单位 ms。 */
static uint32_t gPurgeOpenMs = 0U;

/* 排氢阀最近一次打开的起始 tick，单位 ms；用于计算当前仍打开的时间。 */
static uint32_t gPurgeOpenStartMs = 0U;

/* 吹扫周期参数，仅在本模块内部使用。 */
typedef struct
{
    uint32_t offTimeMs; /* 阀门关闭阶段持续时间，单位毫秒 */
    uint32_t onTimeMs;  /* 阀门打开阶段持续时间，单位毫秒 */
} HydrogenCycleParams;

static uint32_t HydrogenControlGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs); /* 计算兼容 tick 回绕的时间差 */
static void HydrogenControlAddPurgeOpenMs(uint32_t elapsedMs); /* 累加排氢阀打开时长并做饱和保护 */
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

/* 累加排氢阀打开时间，超过 uint32_t 上限时保持饱和，避免统计值回绕误导 UI。 */
static void HydrogenControlAddPurgeOpenMs(uint32_t elapsedMs)
{
    if (elapsedMs > (HYDROGEN_CONTROL_U32_MAX - gPurgeOpenMs))
    {
        /* 累计时间只用于诊断和效率计算，溢出时钳到最大值比回绕成小值更安全。 */
        gPurgeOpenMs = HYDROGEN_CONTROL_U32_MAX;
    }
    else
    {
        gPurgeOpenMs += elapsedMs;
    }
}

/* 设置运行吹扫参数，调用方应在启动氢控流程前设置，避免运行中突然改变排气节拍。 */
ErrorStatus HydrogenControlSetPurgeParams(const HydrogenPurgeParam *params, uint8_t count)
{
    uint8_t index = 0U;
    uint8_t lastCurrentA = 0U;

    if ((params == NULL) || (count != HYDROGEN_CONTROL_PURGE_PARAM_COUNT))
    {
        /* 参数表为空或档位数量不匹配时拒绝更新，避免运行时读到半套参数。 */
        return ERROR;
    }

    for (index = 0U; index < HYDROGEN_CONTROL_PURGE_PARAM_COUNT; index++)
    {
        if ((params[index].currentA == 0U) ||
            (params[index].intervalSec == 0U) ||
            (params[index].openTime100ms == 0U))
        {
            /* 电流阈值、间隔、开阀时间都不允许为 0，否则会导致分档或定时异常。 */
            return ERROR;
        }

        if ((index != 0U) && (params[index].currentA <= lastCurrentA))
        {
            /* 电流档位必须递增，保证 HydrogenControlGetCycleParams() 的分支判断可解释。 */
            return ERROR;
        }

        lastCurrentA = params[index].currentA;
    }

    for (index = 0U; index < HYDROGEN_CONTROL_PURGE_PARAM_COUNT; index++)
    {
        /* 校验全部通过后再整体写入，避免前半段已更新、后半段失败造成状态不一致。 */
        gHydrogenControlPurgeParams[index] = params[index];
    }

    return SUCCESS;
}

/* 根据输入电流选择当前正常吹扫周期。 */
static HydrogenCycleParams HydrogenControlGetCycleParams(float currentA)
{
    HydrogenCycleParams params;

    if (currentA < (float)gHydrogenControlPurgeParams[0].currentA)
    {
        /* 低电流段沿用第一组吹扫参数。 */
        params.offTimeMs = (uint32_t)gHydrogenControlPurgeParams[0].intervalSec * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)gHydrogenControlPurgeParams[0].openTime100ms * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < (float)gHydrogenControlPurgeParams[1].currentA)
    {
        /* 第二电流段沿用第二组吹扫参数。 */
        params.offTimeMs = (uint32_t)gHydrogenControlPurgeParams[1].intervalSec * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)gHydrogenControlPurgeParams[1].openTime100ms * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < (float)gHydrogenControlPurgeParams[2].currentA)
    {
        /* 第三电流段沿用第三组吹扫参数。 */
        params.offTimeMs = (uint32_t)gHydrogenControlPurgeParams[2].intervalSec * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)gHydrogenControlPurgeParams[2].openTime100ms * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < (float)gHydrogenControlPurgeParams[3].currentA)
    {
        /* 第四电流段沿用第四组吹扫参数。 */
        params.offTimeMs = (uint32_t)gHydrogenControlPurgeParams[3].intervalSec * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)gHydrogenControlPurgeParams[3].openTime100ms * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else if (currentA < (float)gHydrogenControlPurgeParams[4].currentA)
    {
        /* 第五电流段沿用第五组吹扫参数。 */
        params.offTimeMs = (uint32_t)gHydrogenControlPurgeParams[4].intervalSec * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)gHydrogenControlPurgeParams[4].openTime100ms * HYDROGEN_CONTROL_TIME_TO_MS;
    }
    else
    {
        /* 超出已配置电流段时，旧逻辑仍回落到最后一组参数。 */
        params.offTimeMs = (uint32_t)gHydrogenControlPurgeParams[4].intervalSec * HYDROGEN_CONTROL_INTERVAL_TO_MS;
        params.onTimeMs = (uint32_t)gHydrogenControlPurgeParams[4].openTime100ms * HYDROGEN_CONTROL_TIME_TO_MS;
    }

    return params;
}

/* 设置排氢阀命令输出，并统计开启次数和累计打开时间。 */
void HydrogenControlSetPurgeOutput(uint8_t enable)
{
    uint8_t nextOn = (enable != 0U) ? 1U : 0U;
    uint32_t nowMs = HAL_GetTick();

    if ((nextOn != 0U) && (gPurgeOutputOn == 0U))
    {
        /* 只有从关到开才算一次排氢，重复写开不重复计数。 */
        if (gPurgeOpenCount < HYDROGEN_CONTROL_U32_MAX)
        {
            gPurgeOpenCount++;
        }
        gPurgeOpenStartMs = nowMs;
        gPurgeOutputOn = 1U;
    }
    else if ((nextOn == 0U) && (gPurgeOutputOn != 0U))
    {
        /* 从开到关时结算本次打开时长，当前仍打开的时间由读取函数实时补上。 */
        HydrogenControlAddPurgeOpenMs(HydrogenControlGetElapsedMs(nowMs, gPurgeOpenStartMs));
        gPurgeOutputOn = 0U;
    }
    else
    {
        /* 状态未变化时只重写 GPIO 命令，保持旧代码重复下发输出的行为。 */
    }

    if (nextOn != 0U)
    {
        /* 统一在本函数内拉高排氢阀输出，保证 Modbus 手动和状态机吹扫统计一致。 */
        HSD_H2out_ctrl_ENABLE;
    }
    else
    {
        /* 统一在本函数内关闭排氢阀输出，避免旁路统计。 */
        HSD_H2out_ctrl_DISABLE;
    }
}

/* 复位排氢阀统计值，保留当前排氢阀输出命令不变。 */
void HydrogenControlResetPurgeStats(void)
{
    gPurgeOpenCount = 0U;
    gPurgeOpenMs = 0U;

    if (gPurgeOutputOn != 0U)
    {
        /* 如果复位统计时阀仍打开，则从当前 tick 重新开始累计本次打开时长。 */
        gPurgeOpenStartMs = HAL_GetTick();
    }
}

/* 获取排氢阀累计开启次数。 */
uint32_t HydrogenControlGetPurgeCount(void)
{
    return gPurgeOpenCount;
}

/* 获取排氢阀累计打开时间，阀当前打开时会实时补上尚未闭合结算的时间。 */
uint32_t HydrogenControlGetPurgeOpenMs(void)
{
    uint32_t totalMs = gPurgeOpenMs;

    if (gPurgeOutputOn != 0U)
    {
        uint32_t liveMs = HydrogenControlGetElapsedMs(HAL_GetTick(), gPurgeOpenStartMs);

        if (liveMs > (HYDROGEN_CONTROL_U32_MAX - totalMs))
        {
            /* 当前打开时间也需要饱和处理，避免 UI 读取到回绕后的错误小值。 */
            totalMs = HYDROGEN_CONTROL_U32_MAX;
        }
        else
        {
            totalMs += liveMs;
        }
    }

    return totalMs;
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
        HydrogenControlSetPurgeOutput(HYDROGEN_CONTROL_VALVE_ON);
        state->valveState = HYDROGEN_CONTROL_VALVE_ON;
    }
    else
    {
        /* 零值统一视为关闭阀门。 */
        HydrogenControlSetPurgeOutput(HYDROGEN_CONTROL_VALVE_OFF);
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

    /* 上电初始化时清零排氢统计，便于本次测试从 0 开始记录。 */
    HydrogenControlResetPurgeStats();

    /* 只清空运行态，不主动改动阀门硬件输出，保持旧版上电前的行为边界。 */
    state->valveState = HYDROGEN_CONTROL_VALVE_OFF;
    state->processLastSwitchTickMs = 0U;
    state->processFirstRun = 1U;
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
