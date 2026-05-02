#include "control_state_machine.h"

#include <stddef.h>

#include "Sys_Config.h"
#include "control_diagnostic.h"
#include "stm32f4xx_hal.h"
#include "sys_ctrl.h"

/* 状态机跟跑模块实现文件。
 * 本文件当前不重写旧 System_StatusSW() 内部逻辑，而是提供 StateMachineStep10ms()
 * 作为新的 while(1) 调度入口。
 * 典型调用顺序为：
 * 1. 主初始化完成后调用 StateMachineRuntimeInit() 一次。
 * 2. while(1) 中持续调用 StateMachineStep10ms()。
 * 3. StateMachineStep10ms() 内部按 10ms 节拍调用旧 System_StatusSW()，然后镜像旧状态和执行器状态。
 * 4. 需要调试时调用 StateMachineGetOutput() 获取最近一次镜像结果。
 */

#define STATE_MACHINE_STEP_PERIOD_MS 10U /* 状态机固定调度周期，单位毫秒 */
#define STATE_MACHINE_OUTPUT_MAX_PCT 100U /* 百分比输出上限，用于风扇占空比限幅 */
#define STATE_MACHINE_FLOAT_10X_SCALE 10.0f /* 浮点物理量转 0.1 单位的缩放系数 */
#define STATE_MACHINE_U16_MAX_AS_FLOAT 65535.0f /* 16 位输出字段的最大可表示值 */
#define STATE_MACHINE_DCDC_DISABLE 0U /* DCDC 镜像关闭状态 */
#define STATE_MACHINE_DCDC_ENABLE 1U /* DCDC 镜像运行状态 */

static StateMachineContext gStateMachineContext; /* 新状态机跟跑上下文，仅保存镜像状态和计数 */
static StateMachineOutput gStateMachineOutput; /* 最近一次跟跑输出镜像，供调试和断点查看 */
static uint32_t gStateMachineLastTickMs; /* 上一次执行旧状态机的系统 tick */
static uint8_t gStateMachineRuntimeReady; /* 跟跑层初始化标志，防止主循环漏调初始化 */

extern uint16_t FAN_Duty_Data; /* PWM 驱动层记录的当前风扇占空比 */
extern volatile float DCDC_Current_IN; /* DCDC 输入电流采样值，单位 A */
extern volatile float DCDC_Current_OUT; /* DCDC 输出电流采样值，单位 A */
extern volatile float DCDC_Voltage_IN; /* DCDC 输入电压采样值，单位 V */
extern volatile float DCDC_Voltage_OUT; /* DCDC 输出电压采样值，单位 V */
extern volatile uint8_t DCDC_Fault_num; /* DCDC 当前故障码，0 表示无故障 */
extern uint8_t StandbyFlag; /* 旧状态机低功耗/停机请求标志 */

static uint32_t StateMachineGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs); /* 计算兼容 tick 回绕的时间差 */
static uint16_t StateMachineConvertFloat10x(float value); /* 将浮点物理量转换为 0.1 单位的 16 位字段 */
static StateMachineState StateMachineMapLegacyStatus(System_Status legacyStatus); /* 将旧 SYSTEM_* 状态映射为新状态机镜像状态 */
static uint8_t StateMachineIsProtectStatus(System_Status legacyStatus); /* 判断旧状态是否已经处于保护类状态 */
static uint8_t StateMachineIsDcdcRunStatus(System_Status legacyStatus); /* 判断旧状态是否处于 DCDC 运行相关阶段 */
static void StateMachineSetState(StateMachineContext *context, StateMachineState nextState); /* 更新新状态机状态并维护 lastState */
static void StateMachineCaptureInput(StateMachineInput *input); /* 采集旧控制全局量，形成纯模型输入快照 */
static void StateMachineCaptureOutput(const StateMachineContext *context, StateMachineOutput *output); /* 采集旧控制执行器状态，形成输出镜像 */
static void StateMachineSyncLegacyStatus(StateMachineContext *context, System_Status legacyStatus); /* 跟随旧状态机结果刷新新状态镜像 */

/* 计算系统 tick 差值，并兼容 32 位毫秒计数回绕。 */
static uint32_t StateMachineGetElapsedMs(uint32_t nowTickMs, uint32_t lastTickMs)
{
    uint32_t elapsedMs = 0U;

    if (nowTickMs >= lastTickMs)
    {
        /* 正常递增时直接相减，避免额外分支干扰 10ms 调度节拍。 */
        elapsedMs = nowTickMs - lastTickMs;
    }
    else
    {
        /* HAL tick 回绕后仍要允许状态机继续调度，防止长时间运行后停机。 */
        elapsedMs = (0xFFFFFFFFU - lastTickMs) + nowTickMs + 1U;
    }

    return elapsedMs;
}

/* 将浮点采样值转换成网页和调试结构常用的 0.1 单位字段。 */
static uint16_t StateMachineConvertFloat10x(float value)
{
    uint16_t result = 0U;

    if (value <= 0.0f)
    {
        /* 负数或异常小值在无符号字段中统一压为 0，避免网页显示溢出。 */
        result = 0U;
    }
    else if ((value * STATE_MACHINE_FLOAT_10X_SCALE) >= STATE_MACHINE_U16_MAX_AS_FLOAT)
    {
        /* 超出 16 位字段可表示范围时直接饱和，避免隐式截断。 */
        result = 0xFFFFU;
    }
    else
    {
        /* 加 0.5 是为了按四舍五入形成 0.1 单位整数。 */
        result = (uint16_t)((value * STATE_MACHINE_FLOAT_10X_SCALE) + 0.5f);
    }

    return result;
}

/* 将旧系统状态映射为新状态机镜像状态，保证跟跑阶段不改变旧状态机判定。 */
static StateMachineState StateMachineMapLegacyStatus(System_Status legacyStatus)
{
    StateMachineState mappedState = kStateStandby;

    switch (legacyStatus)
    {
    case SYSTEM_SELF_TESTING:
        mappedState = kStateSelfTest;
        break;

    case SYSTEM_STANDBY:
        mappedState = kStateStandby;
        break;

    case SYSTEM_STARTING:
        mappedState = kStateStartup;
        break;

    case SYSTEM_RUNNING:
        mappedState = kStateRun;
        break;

    case SYSTEM_ALARM:
        mappedState = kStateAlarm;
        break;

    case SYSTEM_SHUTTING_DOWN:
    case SYSTEM_SHUTDOWN:
        mappedState = kStateShutdown;
        break;

    case SYSTEM_PROTECT_SHUTDOWN:
    case SYSTEM_CRITICAL_SHUTDOWN:
    case SYSTEM_STARTUP_FAILURE:
        mappedState = kStateFaultShutdown;
        break;

    case SYSTEM_TEST:
        mappedState = kStateTest;
        break;

    default:
        /* 未识别旧状态时退回待机镜像，不主动干预旧状态机真实状态。 */
        mappedState = kStateStandby;
        break;
    }

    return mappedState;
}

/* 判断旧状态是否已经处于保护或故障停机路径。 */
static uint8_t StateMachineIsProtectStatus(System_Status legacyStatus)
{
    uint8_t protectActive = 0U;

    switch (legacyStatus)
    {
    case SYSTEM_PROTECT_SHUTDOWN:
    case SYSTEM_CRITICAL_SHUTDOWN:
    case SYSTEM_STARTUP_FAILURE:
        /* 这些状态本身就是保护结果，供纯模型和调试层统一识别。 */
        protectActive = 1U;
        break;

    default:
        protectActive = 0U;
        break;
    }

    return protectActive;
}

/* 判断旧状态是否处于 DCDC 可能运行或降载的阶段。 */
static uint8_t StateMachineIsDcdcRunStatus(System_Status legacyStatus)
{
    uint8_t dcdcEnable = STATE_MACHINE_DCDC_DISABLE;

    switch (legacyStatus)
    {
    case SYSTEM_RUNNING:
    case SYSTEM_ALARM:
    case SYSTEM_SHUTTING_DOWN:
        /* 运行、告警和软停机阶段 DCDC 可能仍在输出或受控降流。 */
        dcdcEnable = STATE_MACHINE_DCDC_ENABLE;
        break;

    default:
        dcdcEnable = STATE_MACHINE_DCDC_DISABLE;
        break;
    }

    return dcdcEnable;
}

/* 执行状态切换，并保留跳转前状态供诊断层追踪。 */
static void StateMachineSetState(StateMachineContext *context, StateMachineState nextState)
{
    if (context == NULL)
    {
        /* 空指针表示调用方上下文异常，直接返回避免写坏内存。 */
        return;
    }

    if (context->state != (uint8_t)nextState)
    {
        /* 只有真实跳转时才更新 lastState，避免状态镜像被重复刷新。 */
        context->lastState = context->state;
        context->state = (uint8_t)nextState;
    }
}

/* 采集旧控制全局变量，形成纯模型输入快照。 */
static void StateMachineCaptureInput(StateMachineInput *input)
{
    System_Status legacyStatus = BAT_realtimeInfo.systemStatus;

    if (input == NULL)
    {
        /* 输入结构为空时无法写入快照，直接返回。 */
        return;
    }

    /* 这里不改旧全局量，只把当前命令和采样值搬进结构体，便于后续 Matlab 跟跑对照。 */
    input->startCmd = (System_Start == 1U) ? 1U : 0U;
    input->stopCmd = ((System_Start == 2U) || (StandbyFlag != 0U)) ? 1U : 0U;
    /* 当前旧协议没有独立复位命令，先固定为 0，避免伪造不存在的控制语义。 */
    input->resetCmd = 0U;
    input->dcdcFaultCode = DCDC_Fault_num;
    input->protectActive = StateMachineIsProtectStatus(legacyStatus);
    input->legacyStatus = (uint8_t)legacyStatus;
    input->legacyLastStatus = gStateMachineContext.legacyStatus;
    input->pileVoltage10x = StateMachineConvertFloat10x(DCDC_Voltage_IN);
    input->pileCurrent10x = StateMachineConvertFloat10x(DCDC_Current_IN);
    input->dcVoltage10x = StateMachineConvertFloat10x(DCDC_Voltage_OUT);
    input->dcCurrent10x = StateMachineConvertFloat10x(DCDC_Current_OUT);
    input->pileTempC = Pile_Temperature;
    input->dcTempC = DC_Temperature;
    input->tickMs = HAL_GetTick();
}

/* 采集旧执行器和目标值，形成新状态机输出镜像。 */
static void StateMachineCaptureOutput(const StateMachineContext *context, StateMachineOutput *output)
{
    if ((context == NULL) || (output == NULL))
    {
        /* 调试输出是只读镜像，入参异常时直接返回，不影响旧控制继续运行。 */
        return;
    }

    /* 输出镜像只读硬件反馈和旧全局目标，不在这里下发任何执行器动作。 */
    output->h2InletValveOn = (HSD_H2in_Status != 0U) ? 1U : 0U;
    output->purgeValveOn = (HSD_H2out_Status != 0U) ? 1U : 0U;
    output->fanDutyPct = (FAN_Duty_Data > STATE_MACHINE_OUTPUT_MAX_PCT) ? STATE_MACHINE_OUTPUT_MAX_PCT : (uint8_t)FAN_Duty_Data;
    output->dcdcEnable = StateMachineIsDcdcRunStatus(BAT_realtimeInfo.systemStatus);
    output->dcdcTargetV10x = StateMachineConvertFloat10x(TargetVoltage);
    output->dcdcTargetI10x = StateMachineConvertFloat10x(TargetCurrent);
    output->state = context->state;
    output->lastState = context->lastState;
    output->legacyStatus = context->legacyStatus;
    output->legacyLastStatus = context->legacyLastStatus;
}

/* 按旧 System_StatusSW() 的真实结果刷新新状态机镜像。 */
static void StateMachineSyncLegacyStatus(StateMachineContext *context, System_Status legacyStatus)
{
    StateMachineState mappedState;

    if (context == NULL)
    {
        /* 跟跑上下文为空时不能记录状态跳转，直接返回避免误写。 */
        return;
    }

    if (context->legacyStatus != (uint8_t)legacyStatus)
    {
        /* 旧状态真实变化时同步保存 last，后续网页诊断可直接看跳转来源。 */
        context->legacyLastStatus = context->legacyStatus;
        context->legacyStatus = (uint8_t)legacyStatus;
    }

    mappedState = StateMachineMapLegacyStatus(legacyStatus);
    StateMachineSetState(context, mappedState);
}

/* 初始化纯状态机模型上下文，默认进入待机态。 */
void StateMachineInit(StateMachineContext *context)
{
    const StateMachineContext emptyContext = {0U};

    if (context == NULL)
    {
        /* 上下文为空时无法初始化，直接返回避免访问非法地址。 */
        return;
    }

    /* 纯模型默认待机，跟跑入口会再根据旧状态机真实状态刷新。 */
    *context = emptyContext;
    context->state = (uint8_t)kStateStandby;
    context->lastState = (uint8_t)kStateStandby;
    context->legacyStatus = (uint8_t)SYSTEM_STANDBY;
    context->legacyLastStatus = (uint8_t)SYSTEM_STANDBY;
}

/* 纯模型 10ms 步进函数，当前只保留状态边界，不下发任何硬件动作。 */
void StateMachineModelStep10ms(StateMachineContext *context, const StateMachineInput *input, StateMachineOutput *output)
{
    if ((context == NULL) || (input == NULL) || (output == NULL))
    {
        /* 纯模型入参必须完整，否则保持外部状态不变。 */
        return;
    }

    /* 纯模型先跟随旧状态，防止当前阶段与旧 System_StatusSW() 产生双主控分歧。 */
    StateMachineSyncLegacyStatus(context, (System_Status)input->legacyStatus);

    /* 计数器只记录在对应阶段的停留时间，方便后续替换启动和停机细节。 */
    if (context->state == (uint8_t)kStateStartup)
    {
        context->startupCnt10ms++;
    }
    else if (context->state == (uint8_t)kStateShutdown)
    {
        context->shutdownCnt10ms++;
    }
    else
    {
        /* 非启动/停机阶段清零阶段计数，避免下次进入时带入旧值。 */
        context->startupCnt10ms = 0U;
        context->shutdownCnt10ms = 0U;
    }

    context->stepCount++;
    StateMachineCaptureOutput(context, output);
}

/* 初始化旧状态机跟跑运行态，主循环开始前调用一次。 */
void StateMachineRuntimeInit(void)
{
    /* 初始化镜像上下文后立刻同步旧状态，保证网页第一次读取就能看到真实状态。 */
    StateMachineInit(&gStateMachineContext);
    StateMachineSyncLegacyStatus(&gStateMachineContext, BAT_realtimeInfo.systemStatus);
    StateMachineCaptureOutput(&gStateMachineContext, &gStateMachineOutput);
    DiagnosticInit();

    /* lastTick 往前回退一个周期，让进入 while(1) 后第一轮可以立即执行旧状态机。 */
    gStateMachineLastTickMs = HAL_GetTick() - STATE_MACHINE_STEP_PERIOD_MS;
    gStateMachineRuntimeReady = 1U;
}

/* 固定 10ms 跟跑入口，while(1) 中持续调用。 */
void StateMachineStep10ms(void)
{
    uint32_t nowTickMs = HAL_GetTick();
    uint32_t elapsedMs = 0U;
    StateMachineInput input = {0U};

    if (gStateMachineRuntimeReady == 0U)
    {
        /* 如果主循环漏调初始化，这里兜底初始化，避免未初始化上下文影响诊断。 */
        StateMachineRuntimeInit();
    }

    elapsedMs = StateMachineGetElapsedMs(nowTickMs, gStateMachineLastTickMs);
    if (elapsedMs < STATE_MACHINE_STEP_PERIOD_MS)
    {
        /* 未到 10ms 时不调用旧状态机，保持固定周期边界。 */
        return;
    }

    /* 本轮只执行一次旧状态机，不做补偿连跑，避免通信或 ADC 卡顿后状态机突发追赶。 */
    gStateMachineLastTickMs = nowTickMs;
    /* 现阶段旧 System_StatusSW() 仍是唯一控制执行器的主控逻辑。 */
    System_StatusSW();

    /* 旧逻辑执行完后再同步状态和诊断，保证记录的是真实结果而不是预测值。 */
    StateMachineCaptureInput(&input);
    StateMachineModelStep10ms(&gStateMachineContext, &input, &gStateMachineOutput);
    DiagnosticSyncStatus();
}

/* 获取最近一次跟跑输出镜像，供调试接口或断点观察。 */
void StateMachineGetOutput(StateMachineOutput *output)
{
    if (output == NULL)
    {
        /* 输出指针为空时直接返回，避免调试接口误传空指针导致异常。 */
        return;
    }

    *output = gStateMachineOutput;
}
