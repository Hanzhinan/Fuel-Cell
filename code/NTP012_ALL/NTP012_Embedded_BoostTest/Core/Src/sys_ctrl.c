/**
 * @file sys_ctrl.c
 * @brief 系统主状态机、启动条件刷新、采样缓存和慢任务调度。
 *
 * 典型调用关系：Init_BAT_Info() 在系统初始化阶段清空状态并初始化氢气/诊断模块；
 * System_StatusSW() 在主循环周期调用，负责状态切换、保护入口调用、DCDC 启停协调
 * 和 Modbus UI 快照字段刷新。DCDC 错误码由 DCDC_TEST_Driver.c 产生，
 * 本文件只调度 FaultSync()，故障字段映射细节由 sys_prot.c 维护。
 */
#include "sys_ctrl.h"

#include <math.h>
#include <string.h>
#include "user.h"
#include "dcConfig.h"
#include "DCDC_TEST_Driver.h"
#include "ADC_Driver.h"
#include "adc.h"
#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "sys_config.h"
#include "sys_prot.h"
#include "tim.h"
#include "usart.h"
#include "ModbusRTU_handle.h"
#include "modbus_registers.h"
#include "System_Data.h"
#include "control_diagnostic.h"
#include "control_command.h"
#include "control_limits.h"
#include "hydrogen_control.h"
#include "temperature_control.h"
#include "param_store.h"
#include "board_param.h"
#include "swo_log.h"

/* 关机吹扫超时计数，100 个 100ms tick 约等于 10s。 */
#define SYS_SHUTDOWN_BLOW_TIMEOUT_TICKS 100U

/* 报警状态下故障消失后的自动恢复计数，保留旧逻辑 10 个 1s tick。 */
#define SYS_ALARM_AUTO_RECOVER_TICKS 10U

/* 自检完成后的等待时间，保持旧 2000ms 延时不变。 */
#define SYS_SELF_TEST_WAIT_MS 2000U

/* 正常关机后回到待机前的等待时间，保持旧 3000ms 延时不变。 */
#define SYS_SHUTDOWN_TO_STANDBY_WAIT_MS 3000U

/* 保护停机后等待 DCDC 停止的时间，保持旧 2000ms 延时不变。 */
#define SYS_PROTECT_DCDC_STOP_WAIT_MS 2000U

/* 默认保护开关启用值，当前只用于真实硬件保护。 */
#define SYS_DEFAULT_PROTECT_SWITCH_ON 1U

/* 传感器 SWO 低频日志周期，保持旧 1000ms 节流，避免运行时刷屏。 */
#define SYS_SENSOR_LOG_INTERVAL_MS 1000U

/* 运行态 100ms 周期，用 HAL_GetTick 差值判断，避免业务函数接收节拍 flag。 */
#define SYS_RUN_100MS 100U

/* UI、故障同步和 SWO 慢任务周期，单位 ms。 */
#define SYS_SLOW_100MS 100U

/* ACC 点火输入消抖次数：SysSlowTask() 每 100ms 调用一次，3 次约等于 300ms。 */
#define SYS_ACC_DEBOUNCE_CYCLE 3U

/* 启动阶段吹扫和启动条件检查周期，单位 ms。 */
#define SYS_START_100MS 100U

/* 正常关机吹扫周期，单位 ms。 */
#define SYS_SHUTDOWN_BLOW_100MS 100U

/* 报警恢复判断周期，单位 ms。 */
#define SYS_ALARM_1S 1000U

/* 报警态氢气处理周期，单位 ms。 */
#define SYS_ALARM_H2_100MS 100U

/* 报警态温控和保护周期，单位 ms。 */
#define SYS_ALARM_PROT_50MS 50U

/* SWO 状态变化日志的无效初值，确保上电后第一帧状态会被打印。 */
#define SYS_TRACE_INVALID_U8 0xFFU

/* 目标电压和输入电流寄存器倍率，10 表示 0.1 物理单位。 */
#define SYS_TARGET_SCALE_10X_U32 10U

/* 目标电压和输入电流换算倍率，10.0 表示 0.1 物理单位转实际值。 */
#define SYS_TARGET_SCALE_10X_FLOAT 10.0f

/* CAN 风扇在线请求占空比最大值，单位百分比。 */
#define SYS_FAN_MAX_PCT 100U

/* 关机原因：系统对外只暴露 SYSTEM_SHUTTING_DOWN，内部用原因区分正常关机和保护停机。 */
typedef enum
{
    kShutNormal = 0U,  /* 正常关机或复位关机 */
    kShutProtect = 1U  /* 运行保护或 DCDC 故障触发的保护停机 */
} ShutReason;

BAT_realtimeInfo_TypeDef BAT_realtimeInfo; /* 系统实时信息缓存，供通信和 UI 读取 */
BAT_baseInfo_TypeDef BAT_baseInfo;         /* 设备基础信息缓存，供通信和 UI 读取 */
IO_TypeDef GEN_CMD;                        /* 通用控制命令缓存 */
uint8_t HyControl;                         /* 氢系统控制标志 */

uint8_t sys_error = 0; /* 系统错误标志，0=无错误 */

uint8_t sys_stopping_flag = 0; /* 系统关机流程标志 */

// 系统运行参数
float inH2Pressure;                                                                                              /* 进氢压力 */
float inH2PressureVolt;                                                                                          /* 进氢压力传感器电压缓存，单位 V */
System_ParaTypeDef System_ParaStructure;                                                                         /* 系统参数缓存 */
int16_t DC_Temperature, Pile_Temperature;                                                                        /* DCDC 温度、电堆温度 */
float PileTempC;                                                                                                  /* 电堆温度小数缓存，单位 degC，供温控平滑计算使用 */
float TargetVoltage;                                                                                             /* DCDC 目标电压参数 */
float TargetCurrent;                                                                                             /* DCDC 输入电流目标参数 */
uint8_t InH2PressProtSW;                                                                                         /* 进氢压力保护开关参数 */
uint8_t System_Start = SYS_START_CMD_NONE;                                                                       /* 系统启停控制状态 */
UiSensorSelfCheckBits ui_sensor_self_check = {0U};                                                               /* UI 字段：传感器自检 bitmask */
uint8_t ui_blow_complete = 0U;                                                                                   /* UI 字段：吹扫完成标志 */
uint8_t ui_dcdc_input_voltage_ok = 0U;                                                                           /* UI 字段：DCDC 输入电压满足启动条件 */
uint8_t ui_dcdc_start_allowed = 0U;                                                                              /* UI 字段：DCDC 允许启动 */
uint16_t ui_start_condition_bits = 0U;                                                                           /* UI 字段：启动条件 bitmask */
uint16_t ui_start_block_reason = UI_START_BLOCK_NONE;                                                            /* UI 字段：当前启动阻塞原因 */
uint16_t ui_reset_reason = UI_RESET_REASON_NONE;                                                                 /* UI 字段：复位/关机来源 */
static HydrogenControlState gHydrogenControlState;                                                               /* 氢气和吹扫控制状态缓存，用于阀状态和定时控制 */
static TemperatureControlState gTemperatureControlState;                                                         /* 温控状态缓存，用于风扇 PID 历史量 */
static uint16_t gStartBlockReason = UI_START_BLOCK_NONE;                                                         /* 状态机内部启动阻塞原因，UI 只读取镜像值 */
static uint16_t gStartBlockLatched = UI_START_BLOCK_NONE;                                                        /* 启动失败原因锁存，避免状态跳转后原因丢失 */
static ShutReason gShutReason = kShutNormal;                                                                     /* 当前关机过渡原因，只供状态机决定最终出口 */
static uint32_t gCanTargetAppliedSeq = 0U;                                                                        /* 已执行的 CAN 目标参数序号，避免周期帧反复写 DCDC。 */
static uint32_t gCanFanAppliedSeq = 0U;                                                                           /* 已执行的 CAN 风扇参数序号，避免周期帧反复写 PWM。 */
static uint32_t gCanValveAppliedSeq = 0U;                                                                         /* 已执行的 CAN 阀参数序号，避免周期帧反复写阀输出。 */
static bool gAccOn = false;                                                                                       /* ACC 点火输入消抖后的稳定状态，100ms 慢任务更新，状态机只读该缓存。 */

/**
 * @brief 读取 ACC 点火输入消抖后的稳定状态。
 * @param 无。
 * @return true 表示 ACC 点火输入稳定为打开，false 表示 ACC 点火输入稳定为关闭。
 * @note 状态由 SysSlowTask() 每 100ms 更新；本函数只读缓存，不直接采样 ADC。
 */
bool SysAccOn(void)
{
    return gAccOn;
}

/**
 * @brief 判断系统主状态跳转是否允许。
 * @param currentState 当前系统状态，取 System_Status。
 * @param nextState 目标系统状态，取 System_Status。
 * @return 1U 表示允许跳转，0U 表示禁止跳转。
 * @note 本函数只约束主状态方向，不执行阀、风扇、DCDC 等硬件动作。
 */
static uint8_t StateCanGo(System_Status currentState, System_Status nextState)
{
    uint8_t allowed = 0U; /* 默认禁止未知跳转，避免后续新增状态时静默乱跳。 */

    if (currentState == nextState)
    {
        /* 重复写入同一状态没有状态语义变化，允许直接返回。 */
        return 1U;
    }

    switch (currentState)
    {
    case SYSTEM_STANDBY:
        if ((nextState == SYSTEM_SELF_TESTING) ||
            (nextState == SYSTEM_STARTING) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 待机只允许上电自检、人工开机、复位关机过渡或急停保护完成态。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_SELF_TESTING:
        if ((nextState == SYSTEM_STANDBY) ||
            (nextState == SYSTEM_STARTUP_FAILURE) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 自检结束回待机，自检失败进启动失败，命令可进入停机或急停。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_STARTING:
        if ((nextState == SYSTEM_RUNNING) ||
            (nextState == SYSTEM_STARTUP_FAILURE) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 启动阶段只能运行、失败、人工停机或急停，不能直接回待机自动绕过流程。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_RUNNING:
        if ((nextState == SYSTEM_ALARM) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 运行态只允许报警、正常/保护关机过渡或急停保护完成态。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_SHUTTING_DOWN:
        if ((nextState == SYSTEM_SHUTDOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 关机过渡结束后只允许落到正常关机完成或保护停机完成。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_SHUTDOWN:
        if ((nextState == SYSTEM_STANDBY) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 正常关机完成后可回待机，也允许复位/急停命令保持旧行为。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_PROTECT_SHUTDOWN:
        if ((nextState == SYSTEM_STANDBY) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 保护停机完成后只能人工重试回待机，或接收复位/急停命令。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_ALARM:
        if ((nextState == SYSTEM_RUNNING) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 报警态只能恢复运行、升级保护/停机或急停。 */
            allowed = 1U;
        }
        break;

    case SYSTEM_STARTUP_FAILURE:
        if ((nextState == SYSTEM_STARTING) ||
            (nextState == SYSTEM_SHUTTING_DOWN) ||
            (nextState == SYSTEM_PROTECT_SHUTDOWN))
        {
            /* 启动失败锁存后，只允许人工重试、停机/复位或急停。 */
            allowed = 1U;
        }
        break;

    default:
        /* 未知状态不允许继续跳转，交给 SWO 日志暴露问题。 */
        allowed = 0U;
        break;
    }

    return allowed;
}

/**
 * @brief 切换系统主状态。
 * @param nextState 目标系统状态，取 System_Status。
 * @return 无。
 * @note 状态机内部统一通过本函数写 systemStatus，保护/通信/执行动作模块不得直接改主状态。
 */
static void StateGo(System_Status nextState)
{
    System_Status currentState = BAT_realtimeInfo.systemStatus; /* 本次跳转前状态，用于合法性判断和日志追踪。 */

    if (StateCanGo(currentState, nextState) == 0U)
    {
        /* 非法跳转直接拦截并打印，避免状态机被后续改动绕过阶段流程。 */
        SWO_LOG_SYS_EVENT("bad_jump",
                          (uint32_t)currentState,
                          (uint32_t)nextState,
                          (uint32_t)System_Start);
        return;
    }

    if (currentState != nextState)
    {
        /* 合法跳转打印一次，方便 SWO 直接看到状态收敛后的跳转来源。 */
        SWO_LOG_SYS_EVENT("jump",
                          (uint32_t)currentState,
                          (uint32_t)nextState,
                          (uint32_t)System_Start);
    }

    BAT_realtimeInfo.systemStatus = nextState;
}

/**
 * @brief 进入上电自检状态。
 * @param 无。
 * @return 无。
 * @note main.c 上电初始化完成后调用；运行期状态切换仍由 System_StatusSW() 内部统一处理。
 */
void SystemBootSelfTest(void)
{
    /* 上电时 Init_BAT_Info() 已清空实时信息，此处通过统一入口进入自检。 */
    StateGo(SYSTEM_SELF_TESTING);
}

/**
 * @brief 设置进氢阀命令输出。
 * @param enable 非 0 表示打开进氢阀，0 表示关闭进氢阀。
 * @return 无。
 * @note 阀没有反馈，本函数只写 GPIO 命令状态，不判断真实阀位。
 */
static void SystemSetH2InletValve(uint8_t enable)
{
    if (enable != 0U)
    {
        /* 启动或正常供氢阶段给进氢阀上电。 */
        HSD_H2in_ctrl_ENABLE;
    }
    else
    {
        /* 停机、测试和电源单测阶段关闭进氢阀，防止误供氢。 */
        HSD_H2in_ctrl_DISABLE;
    }
}

/**
 * @brief 设置排气阀命令输出。
 * @param enable 非 0 表示打开排气阀，0 表示关闭排气阀。
 * @return 无。
 * @note 阀没有反馈，本函数只写 GPIO 命令状态，不判断真实阀位。
 */
static void SystemSetH2OutletValve(uint8_t enable)
{
    /* 排气阀输出统一交给氢控模块，保证状态机兜底关阀也会进入排氢统计。 */
    HydrogenControlSetPurgeOutput(enable);
}

/**
 * @brief 读取风扇基础占空比参数。
 * @param 无。
 * @return 风扇基础占空比，单位百分比。
 * @note 当前启动风扇和关机冷却风扇共用该参数，默认值仍为 30%。
 */
static uint16_t SysFanBaseDuty(void)
{
    const ParamData *param = ParamGetAll();

    if (param == NULL)
    {
        /* 参数表异常时使用默认参数兜底，避免风扇基础输出丢失。 */
        return (uint16_t)kParamDefault.bootFanDutyPct;
    }

    return (uint16_t)param->bootFanDutyPct;
}

/**
 * @brief 读取关机后允许关闭风扇的温度。
 * @param 无。
 * @return 允许关闭风扇的电堆温度，单位 degC。
 * @note 默认值为 28.0degC；该参数只决定关机冷却何时停风扇，不参与温度保护。
 */
static float SysFanOffTempC(void)
{
    const ParamData *param = ParamGetAll();
    uint16_t offTemp10x = kParamDefault.shutFanOffTemp10x;

    if (param != NULL)
    {
        /* 关机冷却退出条件读当前参数，便于后续在线标定风扇延时关闭边界。 */
        offTemp10x = param->shutFanOffTemp10x;
    }

    return ((float)offTemp10x) * 0.1f;
}

/**
 * @brief 设置风扇 PWM 占空比。
 * @param dutyPct 风扇占空比百分比，超过 100 时自动限幅。
 * @return 无。
 * @note TIM1 频率已在 tim.c 固定配置为 25kHz，本函数只用 HAL 官方接口启停和更新占空比。
 */
static void SystemSetFanDutyPct(uint16_t dutyPct)
{
    /* 状态机只给逻辑占空比，具体 PWM 输出统一放在温控模块。 */
    TempCtrlSetFanDuty(dutyPct);
}

/**
 * @brief 执行停机完成态风扇冷却。
 * @param 无。
 * @return 无。
 * @note 关机过渡不再等待温度下降；完成态继续保留 30% 冷却，温度低于目标后再关风扇。
 */
static void SysFanCool(void)
{
    if (PileTempC > SysFanOffTempC())
    {
        /* 停机完成后仍给电堆/DCDC 余热冷却，避免关机瞬间风扇掉到 0。 */
        SystemSetFanDutyPct(SysFanBaseDuty());
    }
    else
    {
        /* 温度已低于关风扇阈值后再关闭风扇。 */
        SystemSetFanDutyPct(0U);
    }
}

/**
 * @brief 请求 DCDC 启动。
 * @param 无。
 * @return 无。
 * @note 只封装状态机对 DCDC 的启动请求，不改变 DCDC_TEST_Driver.c 内部状态机和保护逻辑。
 */
static void SystemRequestDcdcStart(void)
{
    /* 外部状态机只发出启动请求，升压闭环和内部故障判断仍由 DCDC 驱动负责。 */
    DCDC_Start();
}

/**
 * @brief 请求 DCDC 立即停止。
 * @param 无。
 * @return 无。
 * @note 用于电源单测停机、关机完成和保护停机后的强制停止，不改变原有调用时机。
 */
static void SystemRequestDcdcStop(void)
{
    /* 保持旧停机语义：状态机进入对应状态时直接调用 DCDC_Stop()。 */
    DCDC_Stop();
}

/**
 * @brief 请求 DCDC 软停机。
 * @param 无。
 * @return 无。
 * @note 用于正常电堆模式下的受控停机流程，不改变旧软停机重复调用策略。
 */
static void SystemRequestDcdcSoftStop(void)
{
    /* 正常停机路径仍走 DCDC_SoftStop()，避免改变降流/关断时序。 */
    DCDC_SoftStop();
}

/**
 * @brief 电源单测模式下立即关闭 DCDC 和外部输出。
 * @param 无。
 * @return 无。
 * @note 该路径不执行氢气吹扫，只用于 DCDC 电源单测模式；正常电堆模式仍走软停机和关机吹扫。
 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
static void SystemStopPowerSupplyTestOutputs(void)
{
    SWO_LOG_DCDC_EVENT("stop_by_sys",
                       (uint32_t)BAT_realtimeInfo.systemStatus,
                       (uint32_t)DCDC_Fault_num,
                       (uint32_t)ui_reset_reason);
    /* 电源单测模式没有供氢流程，停机时直接关 DCDC、阀和风扇，避免输出保持。 */
    SystemRequestDcdcStop();
    SystemSetH2InletValve(0U);
    SystemSetH2OutletValve(0U);
    SystemSetFanDutyPct(0U);
}

/**
 * @brief 完成电源单测模式下的停机状态收尾。
 * @param shutdownCnt 关机吹扫计数指针，不能为 NULL。
 * @return 无。
 * @note 电源单测模式不走氢气吹扫，本函数只保留立即停机语义，并集中清理状态机计数。
 */
static void SystemFinishPowerSupplyTestShutdown(uint8_t *shutdownCnt)
{
    if (shutdownCnt == NULL)
    {
        /* 指针异常说明状态机调用错误，直接返回，避免写坏局部静态计数。 */
        return;
    }

    /* 电源单测模式停机时先关闭所有外部输出，再清理状态机计数，避免输出状态残留。 */
    SystemStopPowerSupplyTestOutputs();
    sys_stopping_flag = 0U;
    *shutdownCnt = 0U;
    System_Start = SYS_START_CMD_NONE;
    if (gShutReason == kShutProtect)
    {
        /* 电源单测模式如果由保护结果触发停机，也要保留保护完成态供 UI 追溯。 */
        ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
        StateGo(SYSTEM_PROTECT_SHUTDOWN);
    }
    else
    {
        StateGo(SYSTEM_SHUTDOWN);
    }
}
#endif

/* 判断温度采样值是否处于传感器有效范围。 */
static uint8_t UiIsTemperatureValid(int16_t temperature)
{
    const BoardParam *board = BoardParamGet();

    if ((board != NULL) && (board->hasStackTempSensor == false))
    {
        /* 升压测试板没有温度传感器，温度读数不能作为启动或升压阻塞条件。 */
        return 1U;
    }

    return ((temperature > -40) && (temperature < 150)) ? 1U : 0U;
}

/* 判断压力传感器原始电压是否处于有效范围。 */
static uint8_t UiIsPressureSensorVoltageValid(float voltage)
{
    return ((voltage > PressureVol_L) && (voltage < PressureVol_H)) ? 1U : 0U;
}

/* 判断当前板级配置是否安装进氢压力传感器。 */
static uint8_t HasInH2PressSensor(void)
{
    const BoardParam *board = BoardParamGet();

    if ((board != NULL) && (board->hasInH2PressureSensor == false))
    {
        /* 当前硬件未安装进氢压力传感器时，启动和保护不能再依赖该传感器。 */
        return 0U;
    }

    return 1U;
}

/* 判断进氢压力传感器是否可用于启动条件；未安装时不阻塞启动。 */
static uint8_t UiIsInH2PressureSensorOk(void)
{
    if (HasInH2PressSensor() == 0U)
    {
        /* 未安装传感器属于板级配置，不应按传感器故障处理。 */
        return 1U;
    }

    return UiIsPressureSensorVoltageValid(inH2PressureVolt);
}

/* 判断进氢压力是否满足启动条件；保护开关关闭或传感器未安装时直接认为满足。 */
static uint8_t UiIsInH2PressureReady(void)
{
    if ((InH2PressProtSW == 0U) || (HasInH2PressSensor() == 0U))
    {
        return 1U;
    }

    return ((inH2Pressure < SYS_PROT_IN_H2_PRESSURE_HIGH_WARN_KPA) &&
            (inH2Pressure > SYS_PROT_IN_H2_PRESSURE_LOW_WARN_KPA)) ? 1U : 0U;
}

/**
 * @brief 判断启动阶段是否允许切入运行态。
 * @param dcStartVolCnt 启动吹扫完成标志，非 0 表示吹扫已完成。
 * @return 1U 表示允许进入 SYSTEM_RUNNING，0U 表示继续停留在 SYSTEM_STARTING。
 * @note 本函数只做启动门槛判断，不触发保护停机；运行后的真实保护仍由 ProtRun() 统一处理。
 */
static uint8_t StartReady(uint8_t dcStartVolCnt)
{
    uint16_t blockReason = UI_START_BLOCK_NONE;                        /* 本次启动阻塞原因，用于 UI 立即显示。 */
    uint16_t inputVoltage10x = ControlLimits_GetDcdcInputVoltage10x(); /* 当前 DCDC 输入电压，单位 0.1V。 */

    if (UiIsTemperatureValid(Pile_Temperature) == 0U)
    {
        /* 温度传感器异常时不能进入运行态，否则运行保护会基于无效温度判断。 */
        blockReason = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
    }
    else if (UiIsInH2PressureSensorOk() == 0U)
    {
        /* 压力传感器电压异常时不能把压力值当成真实供氢条件。 */
        blockReason = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
    }
    else if (UiIsInH2PressureReady() == 0U)
    {
        /* 进氢阀已打开后仍未达到压力条件，只停留启动态等待，不进入运行态再触发保护。 */
        blockReason = UI_START_BLOCK_IN_H2_PRESSURE_LOW;
    }
    else if (dcStartVolCnt == 0U)
    {
        /* 启动吹扫未完成前不允许进入运行态，避免 DCDC 提前启动。 */
        blockReason = UI_START_BLOCK_BLOW_NOT_COMPLETE;
    }
    else if (ControlLimits_CheckDcdcInputVoltage10x(inputVoltage10x) != CONTROL_LIMIT_RESULT_OK)
    {
        /* DCDC 输入电压不在 15.0V~30.0V 范围内时，只等待条件恢复，不请求升压。 */
        blockReason = UI_START_BLOCK_STACK_VOLTAGE_LOW;
    }
    else
    {
        /* 内部启动条件已满足，清除内部阻塞原因；UI 镜像由 StartSync() 统一刷新。 */
        gStartBlockReason = UI_START_BLOCK_NONE;
        gStartBlockLatched = UI_START_BLOCK_NONE;
        return 1U;
    }

    /* 状态机内部先锁存原因，避免启动失败路径再反读 UI 镜像字段。 */
    gStartBlockReason = blockReason;
    gStartBlockLatched = blockReason;
    return 0U;
}

/**
 * @brief 处理启动条件失败。
 * @param blockReason 当前启动阻塞原因，取 UI_START_BLOCK_xxx。
 * @return 无。
 * @note 启动吹扫完成后若关键条件仍不满足，必须锁存失败，禁止后续条件恢复时自动进入运行态。
 */
static void StartFail(uint16_t blockReason)
{
    /* 启动失败对应的具体旧保护码由保护服务统一维护，状态机只负责执行安全动作和切状态。 */
    ProtRecordStartFail(blockReason);

    /* 启动失败必须断开输出，防止用户接回管路或电源后系统自动发电。 */
    SystemRequestDcdcStop();
    SystemSetH2InletValve(0U);
    SystemSetH2OutletValve(0U);
    System_Start = SYS_START_CMD_NONE;
    ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
    StateGo(SYSTEM_STARTUP_FAILURE);
    /* 启动失败不是周期保护触发，立即同步一次，避免 UI 短暂显示“失败但无故障码”。 */
    FaultSync();
}

/**
 * @brief 处理统一开机命令。
 * @param 无。
 * @return 无。
 * @note 只在允许人工重新启动的状态接收开机；运行中重复 START 会被忽略，避免周期 CAN 报文把状态拉回待机。
 */
static void CmdStart(void)
{
    sys_data.system_status = STATUS_RUNNING;

    if ((BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY) ||
        (BAT_realtimeInfo.systemStatus == SYSTEM_SHUTDOWN) ||
        (BAT_realtimeInfo.systemStatus == SYSTEM_PROTECT_SHUTDOWN))
    {
        /* 正常可开机状态先回待机入口，再由待机分支进入启动流程。 */
        StateGo(SYSTEM_STANDBY);
        ui_reset_reason = UI_RESET_REASON_NONE;
        System_Start = SYS_START_CMD_POWER_ON;
    }
    else if (BAT_realtimeInfo.systemStatus == SYSTEM_STARTUP_FAILURE)
    {
        /* 启动失败态保留当前状态，由该状态分支重新清计数、关输出并重走启动流程。 */
        ui_reset_reason = UI_RESET_REASON_NONE;
        System_Start = SYS_START_CMD_POWER_ON;
    }
    else if (BAT_realtimeInfo.systemStatus == SYSTEM_SHUTTING_DOWN)
    {
        /*
         * 关机过渡中不能立即打断停机吹扫和 DCDC 停止动作。
         * 这里仅锁存人工重启请求，等进入关机完成态或保护停机完成态后再重走启动流程。
         */
        System_Start = SYS_START_CMD_POWER_ON;
    }
    else
    {
        /* 启动中、运行中、报警中和关机过渡中忽略重复开机，避免状态倒退。 */
    }
}

/**
 * @brief 处理统一关机命令。
 * @param 无。
 * @return 无。
 * @note 普通关机只进入正常关机过渡，不清保护历史字段。
 */
static void CmdStop(void)
{
    sys_data.system_status = STATUS_STANDBY;

    if ((BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY) ||
        (BAT_realtimeInfo.systemStatus == SYSTEM_SHUTDOWN))
    {
        /* 已经没有运行输出时只清命令，避免空停机重复进入过渡态。 */
        System_Start = SYS_START_CMD_NONE;
        return;
    }

    gShutReason = kShutNormal;
    StateGo(SYSTEM_SHUTTING_DOWN);
    System_Start = SYS_START_CMD_SOFT_SHUTDOWN;
}

/**
 * @brief 处理统一复位命令。
 * @param 无。
 * @return 无。
 * @note 复位命令保持旧语义：先进入关机过渡，结束后再由待机入口重新开机。
 */
static void CmdReset(void)
{
    sys_data.system_status = STATUS_INIT;
    sys_data.fault_level = FAULT_NONE;
    sys_data.fault_code1 = 0U;
    sys_data.fault_code2 = 0U;
    gShutReason = kShutNormal;
    ui_reset_reason = UI_RESET_REASON_CMD_RESET;
    StateGo(SYSTEM_SHUTTING_DOWN);
    System_Start = SYS_START_CMD_POWER_ON;
}

/**
 * @brief 处理统一急停命令。
 * @param 无。
 * @return 无。
 * @note 急停是安全动作，收到后立即停 DCDC 请求并关闭阀输出，再进入保护停机完成态。
 */
static void CmdEstop(void)
{
    sys_data.system_status = STATUS_FAULT;
    sys_data.fault_level = FAULT_ERROR;
    gShutReason = kShutProtect;
    sys_error = 1U;
    ui_reset_reason = UI_RESET_REASON_EMERGENCY_STOP;
    System_Start = SYS_START_CMD_NONE;

    /* 急停不等待普通关机吹扫流程，先关闭高风险输出。 */
    SystemRequestDcdcStop();
    SystemSetH2InletValve(0U);
    SystemSetH2OutletValve(0U);
    StateGo(SYSTEM_PROTECT_SHUTDOWN);
}

/**
 * @brief 执行 CAN 来源的目标电压和输入限流参数。
 * @param 无。
 * @return 无。
 * @note 当前只接 CAN 参数槽，Modbus 仍保留原直接写 DCDC 路径，避免影响已验证的 485 控制。
 */
static void CmdTargetTask(void)
{
    ControlCommandSnapshot snapshot;                       /* 命令调度层快照，只读取最新参数槽。 */
    ControlLimitResult limitResult = CONTROL_LIMIT_RESULT_OK; /* 目标参数二次校验结果。 */

    (void)memset(&snapshot, 0, sizeof(snapshot));
    ControlCommand_GetSnapshot(&snapshot);

    if (snapshot.hasTargetCache == 0U)
    {
        /* 没有目标参数缓存时不写 DCDC，避免主循环空跑反复刷新目标。 */
        return;
    }

    if (snapshot.targetCommand.source != CONTROL_COMMAND_SOURCE_CAN)
    {
        /* 先只让 CAN 在线目标走统一执行层；485 路径后续确认后再收口。 */
        return;
    }

    if (snapshot.targetCommand.sequence == gCanTargetAppliedSeq)
    {
        /* CAN 周期帧会被命令层去重，同一接受序号只允许执行一次。 */
        return;
    }

    limitResult = ControlLimits_CheckCurrentDcdcTarget10x(snapshot.targetCommand.targetVoltage10x,
                                                          snapshot.targetCommand.inputCurrent10x);
    if (limitResult != CONTROL_LIMIT_RESULT_OK)
    {
        /* 执行前再用当前输入电压复核一次，防止缓存命令在电压变化后越过升压边界。 */
        gCanTargetAppliedSeq = snapshot.targetCommand.sequence;
#if (SWO_LOG_COMMAND_ENABLE != 0U)
        SWO_LogEvent("CMD",
                     "target_rej",
                     (uint32_t)limitResult,
                     ((uint32_t)snapshot.targetCommand.targetVoltage10x / SYS_TARGET_SCALE_10X_U32),
                     ((uint32_t)snapshot.targetCommand.inputCurrent10x / SYS_TARGET_SCALE_10X_U32));
#endif
        return;
    }

    TargetVoltage = (float)snapshot.targetCommand.targetVoltage10x / SYS_TARGET_SCALE_10X_FLOAT;
    TargetCurrent = (float)snapshot.targetCommand.inputCurrent10x / SYS_TARGET_SCALE_10X_FLOAT;
    DCDC_SetTargets(TargetVoltage, TargetCurrent);
    gCanTargetAppliedSeq = snapshot.targetCommand.sequence;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    /* 打印实际写入目标，现场用 CANoe 发 48V/10A 时应看到 a=48 b=10。 */
    SWO_LogEvent("CMD",
                 "target_apply",
                 ((uint32_t)snapshot.targetCommand.targetVoltage10x / SYS_TARGET_SCALE_10X_U32),
                 ((uint32_t)snapshot.targetCommand.inputCurrent10x / SYS_TARGET_SCALE_10X_U32),
                 snapshot.targetCommand.sequence);
#endif
}

/**
 * @brief 执行 CAN 来源的风扇占空比参数。
 * @param 无。
 * @return 无。
 * @note 当前只接 CAN 风扇参数槽；同一接受序号只执行一次，避免 CAN 周期帧反复写 PWM。
 */
static void CmdFanTask(void)
{
    ControlCommandSnapshot snapshot; /* 命令调度层快照，只读取最新风扇参数槽。 */

    (void)memset(&snapshot, 0, sizeof(snapshot));
    ControlCommand_GetSnapshot(&snapshot);

    if (snapshot.hasFanCache == 0U)
    {
        /* 没有风扇在线命令时不改温控输出，避免影响当前自动温控策略。 */
        return;
    }

    if (snapshot.fanCommand.source != CONTROL_COMMAND_SOURCE_CAN)
    {
        /* 本轮只让 CAN 在线风扇请求走统一执行层，避免改变 485 已验证路径。 */
        return;
    }

    if (snapshot.fanCommand.sequence == gCanFanAppliedSeq)
    {
        /* CANoe 周期帧会被命令层去重，同一接受序号只允许执行一次。 */
        return;
    }

    gCanFanAppliedSeq = snapshot.fanCommand.sequence;
    if (snapshot.fanCommand.fanDutyPercent > SYS_FAN_MAX_PCT)
    {
#if (SWO_LOG_COMMAND_ENABLE != 0U)
        /* 执行层再做一次上限兜底，防止后续其它入口绕过 CAN 层校验。 */
        SWO_LogEvent("CMD",
                     "fan_rej",
                     (uint32_t)snapshot.fanCommand.fanDutyPercent,
                     SYS_FAN_MAX_PCT,
                     snapshot.fanCommand.sequence);
#endif
        return;
    }

    SystemSetFanDutyPct(snapshot.fanCommand.fanDutyPercent);

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "fan_apply",
                 (uint32_t)snapshot.fanCommand.fanDutyPercent,
                 (uint32_t)snapshot.fanCommand.source,
                 snapshot.fanCommand.sequence);
#endif
}

/**
 * @brief 执行 CAN 来源的进氢阀和排气阀参数。
 * @param 无。
 * @return 无。
 * @note 阀没有反馈，本函数只执行命令输出；正常氢控服务仍可能在后续周期接管阀时序。
 */
static void CmdValveTask(void)
{
    ControlCommandSnapshot snapshot; /* 命令调度层快照，只读取最新阀参数槽。 */

    (void)memset(&snapshot, 0, sizeof(snapshot));
    ControlCommand_GetSnapshot(&snapshot);

    if (snapshot.hasValveCache == 0U)
    {
        /* 没有阀在线命令时不改氢气输出，避免影响当前启动/运行供氢策略。 */
        return;
    }

    if (snapshot.valveCommand.source != CONTROL_COMMAND_SOURCE_CAN)
    {
        /* 本轮只让 CAN 在线阀请求走统一执行层，避免改变 485 已验证路径。 */
        return;
    }

    if (snapshot.valveCommand.sequence == gCanValveAppliedSeq)
    {
        /* 同一阀命令序号只执行一次，避免周期帧持续抢占状态机的氢控动作。 */
        return;
    }

    gCanValveAppliedSeq = snapshot.valveCommand.sequence;
    if ((snapshot.valveCommand.valveMask & CONTROL_COMMAND_VALVE_MASK_INLET) != 0U)
    {
        /* 仅当进氢阀 bit 有效时写进氢阀，支持以后只改单个阀。 */
        SystemSetH2InletValve((snapshot.valveCommand.inletValveOn != 0U) ? 1U : 0U);
    }

    if ((snapshot.valveCommand.valveMask & CONTROL_COMMAND_VALVE_MASK_PURGE) != 0U)
    {
        /* 仅当排气阀 bit 有效时写排气阀，排气统计仍由 HydrogenControlSetPurgeOutput() 维护。 */
        SystemSetH2OutletValve((snapshot.valveCommand.purgeValveOn != 0U) ? 1U : 0U);
    }

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "valve_apply",
                 (uint32_t)snapshot.valveCommand.inletValveOn,
                 (uint32_t)snapshot.valveCommand.purgeValveOn,
                 snapshot.valveCommand.sequence);
#endif
}

/**
 * @brief 执行一条统一动作命令。
 * @param command 已消费的统一动作命令，不能为 NULL。
 * @return 无。
 * @note 当前动作槽只接管 START/STOP/RESET/ESTOP；参数类命令由对应 Cmd*Task() 执行。
 */
static void CmdApply(const ControlCommand *command)
{
    if (command == NULL)
    {
        return;
    }

    switch (command->type)
    {
    case CONTROL_COMMAND_TYPE_START:
        CmdStart();
        break;

    case CONTROL_COMMAND_TYPE_STOP:
        CmdStop();
        break;

    case CONTROL_COMMAND_TYPE_RESET:
        CmdReset();
        break;

    case CONTROL_COMMAND_TYPE_ESTOP:
        CmdEstop();
        break;

    case CONTROL_COMMAND_TYPE_NONE:
    case CONTROL_COMMAND_TYPE_SET_TARGET:
    case CONTROL_COMMAND_TYPE_SET_FAN:
    case CONTROL_COMMAND_TYPE_SET_VALVE:
    default:
        /* 参数类命令还未切执行入口，本轮只消费动作槽。 */
        break;
    }
}

/**
 * @brief 状态机统一命令消费任务。
 * @param 无。
 * @return 无。
 * @note 先执行参数槽，再消费动作槽，保证同一帧 48V/10A+开机时目标先写入。
 */
static void CmdTask(void)
{
    ControlCommand command;

    CmdTargetTask();
    CmdFanTask();
    CmdValveTask();

    (void)memset(&command, 0, sizeof(command));
    if (ControlCommand_Consume(&command) != 0U)
    {
        CmdApply(&command);
    }
}

/**
 * @brief 状态机消费保护服务返回结果。
 * @param result ProtRun() 返回的保护结果指针，不能为 NULL。
 * @return 无。
 * @note 保护服务只负责判断和写故障字段；这里统一决定是否进入报警态或关机过渡态。
 */
static void ProtToState(const ProtectionEvalResult *result)
{
    uint8_t needProtectShutdown = 0U; /* 非 0 表示本轮保护结果要求系统进入保护停机。 */

    if (result == NULL)
    {
        /* 防御空指针，避免保护调度异常时误切状态。 */
        return;
    }

    if ((result->action >= PROTECTION_ACTION_SHUTDOWN_SYSTEM) || (result->dcdcFaultCode != 0U))
    {
        needProtectShutdown = 1U;
    }

    if (needProtectShutdown != 0U)
    {
        /*
         * 运行态保护和 DCDC 故障都进入统一关机过渡态；
         * 最终进入正常关机还是保护停机，由内部关机原因决定，不再新增公开状态。
         */
        sys_error = 1U;
        gShutReason = kShutProtect;
        ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
        System_Start = SYS_START_CMD_NONE;
        StateGo(SYSTEM_SHUTTING_DOWN);
        /* 保护触发同一帧立即同步 UI 字段，避免先露出报警码再变保护码。 */
        FaultSync();
    }
    else if (result->action == PROTECTION_ACTION_WARNING)
    {
        /* 一级报警只从运行态进入报警态，报警态恢复仍由 SystemProcessAlarm() 控制。 */
        if (BAT_realtimeInfo.systemStatus == SYSTEM_RUNNING)
        {
            StateGo(SYSTEM_ALARM);
        }
        FaultSync();
    }
    else
    {
        /* 无保护动作时不切状态，周期 FaultSync() 会继续刷新 UI 缓存。 */
    }
}

/* 刷新 UI 启动条件、自检 bitmask 和启动阻塞原因。 */
static void StartSync(uint8_t dcStartVolCnt)
{
    uint16_t conditionBits = 0U;                                       /* 启动条件 bitmask 临时值 */
    uint16_t blockReason = UI_START_BLOCK_NONE;                        /* 启动阻塞原因临时值 */
    uint16_t inputVoltage10x = ControlLimits_GetDcdcInputVoltage10x(); /* DCDC 输入电压，单位 0.1V，用于统一启动限制。 */
    uint8_t inH2PressureOk = 0U;                                       /* 进氢压力就绪状态 */

#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
    /*
     * 升压测试板不接电堆温度和进氢压力传感器。
     * 这里直接把两项自检/启动条件置为通过，彻底屏蔽传感器对升压测试的影响，
     * 避免后续板级配置或 ADC 异常又把 BoostTest 版本卡在假故障上。
     */
    ui_sensor_self_check.all = 0U;
    ui_sensor_self_check.bit.stack_temp_ok = 1U;
    ui_sensor_self_check.bit.in_h2_pressure_ok = 1U;

    /* 电源单测 DCDC 时没有真实吹扫流程，UI 启动条件按 15.0V~30.0V 共用输入范围判断。 */
    ui_dcdc_input_voltage_ok =
        (ControlLimits_CheckDcdcInputVoltage10x(inputVoltage10x) == CONTROL_LIMIT_RESULT_OK) ? 1U : 0U;
    ui_blow_complete = 1U;
    inH2PressureOk = 1U;
#else
    ui_sensor_self_check.all = 0U;
    ui_sensor_self_check.bit.stack_temp_ok = UiIsTemperatureValid(Pile_Temperature);
    ui_sensor_self_check.bit.in_h2_pressure_ok = UiIsInH2PressureSensorOk();

    /* 正常电堆模式按文档允许 15.0V~18.0V 额定工作区启动，仍限制高于 30.0V 的开路/异常输入。 */
    ui_dcdc_input_voltage_ok =
        (ControlLimits_CheckDcdcInputVoltage10x(inputVoltage10x) == CONTROL_LIMIT_RESULT_OK) ? 1U : 0U;
    ui_blow_complete = (dcStartVolCnt != 0U) ? 1U : 0U;
    inH2PressureOk = UiIsInH2PressureReady();
#endif

    if (ui_dcdc_input_voltage_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_STACK_VOLTAGE_OK;
    }
    if (inH2PressureOk != 0U)
    {
        conditionBits |= UI_START_CONDITION_IN_H2_PRESSURE_OK;
    }
    if (ui_sensor_self_check.bit.stack_temp_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_STACK_TEMP_SENSOR_OK;
    }
    if (ui_sensor_self_check.bit.in_h2_pressure_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_IN_H2_PRESSURE_SENSOR_OK;
    }
    if (ui_blow_complete != 0U)
    {
        conditionBits |= UI_START_CONDITION_BLOW_COMPLETE;
    }

    /* DCDC 启动允许条件：吹扫完成且输入电压满足。 */
    ui_dcdc_start_allowed = ((ui_blow_complete != 0U) && (ui_dcdc_input_voltage_ok != 0U)) ? 1U : 0U;
    if (ui_dcdc_start_allowed != 0U)
    {
        conditionBits |= UI_START_CONDITION_DCDC_START_ALLOWED;
    }
    ui_start_condition_bits = conditionBits;

    /* 根据当前系统状态生成 UI 启动阻塞原因。 */
    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_SELF_TESTING:
        if (ui_sensor_self_check.bit.stack_temp_ok == 0U)
        {
            blockReason = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
        }
        else if ((InH2PressProtSW != 0U) &&
                 (HasInH2PressSensor() != 0U) &&
                 (ui_sensor_self_check.bit.in_h2_pressure_ok == 0U))
        {
            blockReason = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
        }
        break;
    case SYSTEM_STARTING:
        if (ui_sensor_self_check.bit.stack_temp_ok == 0U)
        {
            blockReason = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
        }
        else if (ui_sensor_self_check.bit.in_h2_pressure_ok == 0U)
        {
            blockReason = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
        }
        else if (inH2PressureOk == 0U)
        {
            blockReason = UI_START_BLOCK_IN_H2_PRESSURE_LOW;
        }
        else if (ui_blow_complete == 0U)
        {
            blockReason = UI_START_BLOCK_BLOW_NOT_COMPLETE;
        }
        else if (ui_dcdc_input_voltage_ok == 0U)
        {
            blockReason = UI_START_BLOCK_STACK_VOLTAGE_LOW;
        }
        else if (ui_dcdc_start_allowed == 0U)
        {
            blockReason = UI_START_BLOCK_DCDC_NOT_ALLOWED;
        }
        break;
    case SYSTEM_STARTUP_FAILURE:
        if (gStartBlockLatched != UI_START_BLOCK_NONE)
        {
            blockReason = gStartBlockLatched;
        }
        else
        {
            blockReason = UI_START_BLOCK_STARTUP_FAILURE_LATCHED;
        }
        break;
    default:
        blockReason = UI_START_BLOCK_NONE;
        break;
    }

    if ((blockReason != UI_START_BLOCK_NONE) &&
        ((BAT_realtimeInfo.systemStatus == SYSTEM_SELF_TESTING) || (BAT_realtimeInfo.systemStatus == SYSTEM_STARTING)))
    {
        /* UI 字段只做镜像；真正给状态机和启动失败出口使用的是内部锁存变量。 */
        gStartBlockLatched = blockReason;
    }

    ui_start_block_reason = blockReason;
}
/* 计算系统 tick 差值，兼容 32 位计数回绕。 */
static uint32_t safe_time_diff(uint32_t current, uint32_t previous)
{
    return (current >= previous) ? (current - previous) : (UINT32_MAX - previous + current + 1U);
}

/**
 * @brief 同步 UI/通信层实时数据缓存。
 * @param 无。
 * @return 无。
 * @note 本函数由 System_StatusSW() 的 100ms 分支调用，只更新实时数据，不执行状态切换、保护判断或日志输出。
 */
static void UiDataSync(void)
{
    /* 100ms 快照只读 ADC 慢速采样缓存和控制状态，不在这里执行状态切换。 */
    /* 进氢压力统一由 ADC_Driver.c 的慢速采样链路换算和滤波；这里不能再用 ADC 电压二次换算，否则会在 18kPa 和真实压力之间跳变。 */
    DC_Temperature = 0;
    System_ParaStructure.ENVtemperature = 0;

    /* 将 DCDC/电堆侧物理量转成旧通信结构使用的 0.1 单位字段。 */
    BAT_realtimeInfo.OutVoltage = (uint16_t)(DCDC_Voltage_IN * 10);
    BAT_realtimeInfo.OutCurrent = (int16_t)(DCDC_Current_IN * 10);
    BAT_realtimeInfo.Temperature = Pile_Temperature;
    BAT_realtimeInfo.DcOutVoltage = (uint16_t)(DCDC_Voltage_OUT * 10);
    BAT_realtimeInfo.DcOutCurrent = (uint16_t)(DCDC_Current_OUT * 10);
}

static void SystemTraceHeartbeat(void);    /* 输出系统心跳 SWO 日志。 */
static void SystemTraceStatusChange(void); /* 输出状态和启停命令变化 SWO 日志。 */

/**
 * @brief 执行 100ms 低频 SWO 日志任务。
 * @param 无。
 * @return 无。
 * @note 本函数只负责观测日志；DCDC 内部日志仍由 DCDC_DebugLogTask_100ms() 在低频任务中输出，禁止放入高频控制中断。
 */
static void SwoTask(void)
{
    static uint32_t lastSensorLogTick = 0U; /* SWO 传感器日志上次输出 tick，用于限制打印频率。 */
    uint32_t nowTickMs = HAL_GetTick();     /* 本次日志任务 tick，传感器日志节流和回绕判断共用同一时间基准。 */

    /* 系统状态日志统一放在 SWO 慢任务里，避免状态机入口混入打印细节。 */
    SystemTraceHeartbeat();
    SystemTraceStatusChange();

    if (safe_time_diff(nowTickMs, lastSensorLogTick) >= SYS_SENSOR_LOG_INTERVAL_MS)
    {
        lastSensorLogTick = nowTickMs;
        SWO_LOG_SENSOR_EVENT("temp",
                             (int32_t)Pile_Temperature,
                             (int32_t)System_ParaStructure.ENVtemperature,
                             (int32_t)DC_Temperature);
        SWO_LOG_SENSOR_EVENT("press10",
                             (int32_t)(inH2Pressure * 10.0f),
                             0,
                             0);
        SWO_LOG_SENSOR_EVENT("dc10",
                             (int32_t)(DCDC_Voltage_IN * 10.0f),
                             (int32_t)(DCDC_Voltage_OUT * 10.0f),
                             (int32_t)(DCDC_Current_IN * 10.0f));
    }

    /* DCDC 低频日志保持 100ms 调度入口，内部再按各自日志开关和节拍限频。 */
    DCDC_DebugLogTask_100ms();
}

/**
 * @brief 执行 UI 100ms 同步任务。
 * @param dcStartVolCnt DCDC 启动电压稳定计数，用于判断吹扫/启动条件是否完成。
 * @return 无。
 * @note 本函数只更新 UI 数据和启动条件，不改变系统状态或硬件输出。
 */
static void UiTask(uint8_t dcStartVolCnt)
{
    UiDataSync();
    StartSync(dcStartVolCnt);
}

/**
 * @brief 执行故障 100ms 同步任务。
 * @param 无。
 * @return 无。
 * @note 真实保护已由运行/报警态 ProtRun() 执行；这里只同步 UI 故障出口，避免保护计数被重复推进。
 */
static void FaultTask(void)
{
    FaultSync();
}

/**
 * @brief 执行系统 100ms 慢任务调度。
 * @param dcStartVolCnt DCDC 启动电压稳定计数，用于刷新 UI 启动条件。
 * @return 无。
 * @note 本函数只调度 UI、故障和 SWO 慢任务，不参与状态切换和执行器控制。
 */
static void SysSlowTask(uint8_t dcStartVolCnt)
{
    static uint32_t lastSlowMs = 0U; /* 慢任务上次执行时间，替代旧 time_100ms 翻转标志。 */
    uint32_t nowMs = HAL_GetTick();  /* HAL tick 为 1ms 递增，uint32_t 差值写法可兼容回绕。 */

    if ((nowMs - lastSlowMs) >= SYS_SLOW_100MS)
    {
        lastSlowMs = nowMs;
        /* ACC 输入在慢任务里统一消抖，状态机和通信层后续只读稳定缓存。 */
        gAccOn = ADC_IsAccOn(SYS_ACC_DEBOUNCE_CYCLE);

        /* UI、故障字段和 SWO 日志统一 100ms 刷新，避免业务任务依赖全局翻转 flag。 */
        UiTask(dcStartVolCnt);
        FaultTask();
        SwoTask();
    }
}

/**
 * @brief 独立等待计时器。
 * @param startMs 可写入的起始 tick 指针，不能为 NULL。
 * @param active 可写入的计时激活标志指针，不能为 NULL。
 * @param waitMs 等待时间，单位 ms。
 * @return 1U 表示等待完成，0U 表示尚未完成或入参异常。
 * @note 每个调用点必须使用自己的 startMs/active，避免旧单实例等待计时互相污染。
 */
static uint8_t WaitDone(uint32_t *startMs, uint8_t *active, uint32_t waitMs)
{
    uint32_t nowMs = HAL_GetTick(); /* HAL tick 为 1ms 递增，uint32_t 差值写法可兼容回绕。 */

    if ((startMs == NULL) || (active == NULL))
    {
        /* 入参异常说明状态机调用点配置错误，直接返回未完成，避免写坏未知地址。 */
        return 0U;
    }

    if (*active == 0U)
    {
        /* 第一次进入等待时只记录起点，下一轮再判断是否到时。 */
        *startMs = nowMs;
        *active = 1U;
        return 0U;
    }

    if ((nowMs - *startMs) >= waitMs)
    {
        /* 等待完成后自动释放本调用点计时器，下一次进入会重新起算。 */
        *active = 0U;
        return 1U;
    }

    return 0U;
}

static uint8_t dcdc_start = 0U; /* DCDC 待启动标志 */

/**
 * @brief 接受待机态开机命令并进入启动状态。
 * @param 无。
 * @return 无。
 * @note 这里只处理状态切换和 UI 启动阻塞原因清理；具体阀、风扇、DCDC 动作仍由 SYSTEM_STARTING 处理。
 */
static void SystemAcceptPowerOnCommand(void)
{
    SWO_LOG_SYS_EVENT("start_accept",
                      (uint32_t)BAT_realtimeInfo.systemStatus,
                      (uint32_t)SYSTEM_STARTING,
                      (uint32_t)gStartBlockLatched);

    /*
     * 新一轮启动先清保护诊断字段，再切启动状态。
     * 这样 UI 在开机命令确认后的下一帧不会继续看到上一轮电堆欠压等旧故障。
     */
    ProtClearCurrentFault();
    FaultSync();
    gStartBlockReason = UI_START_BLOCK_NONE;
    gStartBlockLatched = UI_START_BLOCK_NONE;
    ui_start_block_reason = UI_START_BLOCK_NONE;
    ui_reset_reason = UI_RESET_REASON_NONE;
    gShutReason = kShutNormal;
    sys_error = 0U;
    System_Start = SYS_START_CMD_NONE;
    StateGo(SYSTEM_STARTING);
}

/**
 * @brief 处理待机态的启停命令。
 * @param 无。
 * @return 无。
 * @note 待机态只接受开机命令；停止命令只清掉旧命令缓存，避免影响下一次开机。
 */
static void SystemProcessStandbyCommand(void)
{
    /* 待机态只请求保护服务清理运行保护残留，状态机不再判断具体旧故障码。 */
    ProtClearStandbyFault();

    if (System_Start == SYS_START_CMD_POWER_ON)
    {
        /* 从待机进入启动，后续动作交给 SYSTEM_STARTING，保持状态机阶段清晰。 */
        SystemAcceptPowerOnCommand();
    }
    else if (System_Start == SYS_START_CMD_STOP_REQUEST)
    {
        /* 待机态收到停止命令没有实际输出需要关闭，只清命令避免残留。 */
        System_Start = SYS_START_CMD_NONE;
    }
}

/**
 * @brief 电源单测模式下跳过传感器自检并回到待机。
 * @param 无。
 * @return 无。
 * @note 电源单测模式不依赖电堆/进氢条件启动 DCDC，因此保留原有跳过自检语义。
 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
static void SystemSkipSelfTestForPowerSupplyMode(void)
{
    ProtClearCurrentFault();
    gStartBlockReason = UI_START_BLOCK_NONE;
    gStartBlockLatched = UI_START_BLOCK_NONE;
    ui_start_block_reason = UI_START_BLOCK_NONE;
    ui_reset_reason = UI_RESET_REASON_NONE;
    SWO_LOG_SYS_EVENT("skip_selftest",
                      (uint32_t)BAT_realtimeInfo.systemStatus,
                      (uint32_t)SYSTEM_STANDBY,
                      (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE);
    StateGo(SYSTEM_STANDBY);
}

/**
 * @brief 电源单测模式下进入运行状态。
 * @param 无。
 * @return 无。
 * @note 该模式只屏蔽电堆/氢气启动流程：阀保持关闭，DCDC 启动请求仍在运行态按输入电压边界判断。
 */
static void SystemEnterPowerSupplyTestRunning(void)
{
    /* 电源单测模式不执行进氢和吹扫，进入运行前必须确保两个阀保持断电关闭。 */
    SystemSetH2InletValve(0U);
    SystemSetH2OutletValve(0U);
    SystemSetFanDutyPct(SysFanBaseDuty());
    /* 进入运行态时不立即启动 DCDC，下一轮运行任务通过输入电压边界后再发启动请求。 */
    dcdc_start = 0U;
    SWO_LOG_SYS_EVENT("test_run",
                      (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE,
                      (uint32_t)(DCDC_Voltage_IN * 10.0f),
                      (uint32_t)System_Start);
    StateGo(SYSTEM_RUNNING);
}

/**
 * @brief 电源单测模式下处理运行态任务。
 * @param 无。
 * @return 无。
 * @note 本函数只保留 DCDC 启动请求、停机命令和 DCDC 故障处理，不执行氢气流程、电堆保护和温控。
 */
static void SystemProcessPowerSupplyTestRunning(void)
{
    static uint32_t lastProtMs = 0U; /* 电源单测保护同步上次执行时间，用于低频刷新 DCDC 故障。 */
    uint32_t nowMs = HAL_GetTick();  /* 当前系统毫秒计数，uint32_t 差值写法可兼容 HAL tick 回绕。 */

    if (ControlLimits_CheckDcdcInputVoltage10x(ControlLimits_GetDcdcInputVoltage10x()) ==
        CONTROL_LIMIT_RESULT_OK)
    {
        /* 电源单测只跳过电堆/氢气启动，DCDC 仍必须满足 15.0V~30.0V 输入边界后才请求启动。 */
        dcdc_start = 1U;
    }

    if (dcdc_start == 1U)
    {
        /* 外部状态机只发启动请求，DCDC 具体升压过程仍由 DCDC_TEST_Driver.c 内部线程负责。 */
        SystemRequestDcdcStart();
        dcdc_start = 0U;
    }

    if ((nowMs - lastProtMs) >= SYS_RUN_100MS)
    {
        ProtectionEvalResult protResult;

        lastProtMs = nowMs;
        /* 电源单测下保护服务只同步 DCDC 故障，不检查电堆/进氢条件。 */
        protResult = ProtRun();
        ProtToState(&protResult);
    }

    if (System_Start == SYS_START_CMD_STOP_REQUEST)
    {
        /* 普通停机命令保持旧流程，由外部命令入口切换停机状态。 */
        System_Start = SYS_START_CMD_NONE;
    }
}
#endif

#if (DCDC_POWER_SUPPLY_TEST_ENABLE != 1U)
/**
 * @brief 正常电堆模式下处理运行态任务。
 * @param 无。
 * @return 无。
 * @note 本函数只收拢原 SYSTEM_RUNNING 的正常电堆分支：DCDC 启动请求、氢气处理、旧保护入口、
 *       温控和停机/故障命令处理；不调整保护规则和 DCDC 驱动策略。
 */
static void SystemProcessNormalRunning(void)
{
    static uint32_t lastRunMs = 0U; /* 运行态 100ms 任务上次执行时间，供氢、保护和温控共用同一节拍。 */
    uint32_t nowMs = HAL_GetTick(); /* 当前系统毫秒计数，uint32_t 差值写法可兼容 HAL tick 回绕。 */

    if (ControlLimits_CheckDcdcInputVoltage10x(ControlLimits_GetDcdcInputVoltage10x()) ==
        CONTROL_LIMIT_RESULT_OK)
    {
        /* 正常电堆模式只在 15.0V~30.0V 输入范围内置位启动请求，不介入 DCDC 内部闭环。 */
        dcdc_start = 1U;
    }

    if (dcdc_start == 1U)
    {
        /* 外部状态机只发启动请求，实际升压过程仍由 DCDC 驱动负责。 */
        SystemRequestDcdcStart();
        dcdc_start = 0U;
    }

    if ((nowMs - lastRunMs) >= SYS_RUN_100MS)
    {
        float stackTemperature = PileTempC;
        ProtectionEvalResult protResult;

        lastRunMs = nowMs;
        /* 运行态 100ms 节拍统一调度供氢、保护和温控，业务函数不再接收节拍 flag。 */
        HydrogenControlProcess(&gHydrogenControlState);
        protResult = ProtRun();
        ProtToState(&protResult);
        (void)TemperatureControlStep(&gTemperatureControlState, stackTemperature);
    }

    if (System_Start == SYS_START_CMD_STOP_REQUEST)
    {
        /* 普通停止命令保持旧行为，只清命令缓存；DCDC 故障由 ProtRun() 统一同步。 */
        System_Start = SYS_START_CMD_NONE;
    }
}

/**
 * @brief 正常电堆模式下处理关机态任务。
 * @param shutdownCnt 关机吹扫计数指针，不能为 NULL。
 * @param dcStartVolCnt DCDC 启动稳定计数指针，不能为 NULL。
 * @return 无。
 * @note 外部状态机只请求一次 DCDC_SoftStop()，软停机过程交给 DCDC 内部执行；
 *       正常关机和保护关机共用吹扫/冷却动作，但最终状态由内部关机原因区分。
 */
static void SystemProcessNormalShutdown(uint8_t *shutdownCnt,
                                        uint8_t *dcStartVolCnt)
{
    static uint32_t lastBlowMs = 0U; /* 关机吹扫上次执行时间，避免继续传 100ms 节拍 flag。 */
    uint32_t nowMs = HAL_GetTick();  /* 当前系统毫秒计数，uint32_t 差值写法可兼容 HAL tick 回绕。 */
    uint8_t isProtectShutdown = (gShutReason == kShutProtect) ? 1U : 0U;

    if ((shutdownCnt == NULL) || (dcStartVolCnt == NULL))
    {
        /* 指针异常说明状态机调用错误，直接返回，避免破坏关机计数和停机标志。 */
        return;
    }

    if (System_Start == SYS_START_CMD_SOFT_SHUTDOWN)
    {
        /* 正常停机先请求 DCDC 软停机，避免直接切断导致输出突变。 */
        gShutReason = kShutNormal;
        isProtectShutdown = 0U;
        SystemRequestDcdcSoftStop();
        System_Start = SYS_START_CMD_NONE;
        *dcStartVolCnt = 0U;
    }
    else if (ui_reset_reason == UI_RESET_REASON_CMD_RESET)
    {
        /* 复位命令也属于正常关机路径，防止沿用上一轮保护停机原因。 */
        gShutReason = kShutNormal;
        isProtectShutdown = 0U;
    }
    else
    {
    }

    SystemSetH2InletValve(0U);
    SystemSetFanDutyPct(SysFanBaseDuty());
    if (((nowMs - lastBlowMs) >= SYS_SHUTDOWN_BLOW_100MS) &&
        (*shutdownCnt < SYS_SHUTDOWN_BLOW_TIMEOUT_TICKS))
    {
        lastBlowMs = nowMs;
        /* 关机阶段吹扫最多保留旧 10s 节拍；风扇冷却不再跟吹扫超时绑定。 */
        HydrogenControlShutBlow(&gHydrogenControlState);
        (*shutdownCnt)++;
    }

    if (*shutdownCnt >= SYS_SHUTDOWN_BLOW_TIMEOUT_TICKS)
    {
        SystemSetH2OutletValve(0U);
        sys_stopping_flag = 0U;

        if (isProtectShutdown == 0U)
        {
            /*
             * 关机吹扫完成后立即进入正常关机完成态。
             * 风扇冷却放到完成态继续执行，避免温度等待卡住状态机重启。
             */
            sys_error = 0U;
            StateGo(SYSTEM_SHUTDOWN);
        }
        else
        {
            /*
             * 保护停机吹扫完成后立即进入保护完成态。
             * 故障追溯保留在完成态，人工 START 可从完成态重新进入启动流程。
             */
            sys_error = 1U;
            ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
            StateGo(SYSTEM_PROTECT_SHUTDOWN);
        }

        *shutdownCnt = 0U;
    }
}
#endif

/**
 * @brief 处理报警状态下的恢复、氢气、温控和保护任务。
 * @param alarmCnt 报警自动恢复计数指针，不能为 NULL。
 * @return 无。
 * @note 本函数只收拢原 SYSTEM_ALARM 逻辑，报警恢复和 DCDC 故障上报均由 ProtRun() 统一处理。
 */
static void SystemProcessAlarm(uint8_t *alarmCnt)
{
    static uint32_t lastAlarmMs = 0U; /* 报警自动恢复计数上次执行时间。 */
    static uint32_t lastH2Ms = 0U;    /* 报警态氢气处理上次执行时间。 */
    static uint32_t lastProtMs = 0U;  /* 报警态温控和保护上次执行时间。 */
    uint32_t nowMs = HAL_GetTick();   /* 当前系统毫秒计数，uint32_t 差值写法可兼容 HAL tick 回绕。 */

    if (alarmCnt == NULL)
    {
        /* 指针异常说明状态机调用错误，直接返回，避免破坏报警恢复计数。 */
        return;
    }

    if ((nowMs - lastAlarmMs) >= SYS_ALARM_1S)
    {
        lastAlarmMs = nowMs;
        if (ProtHasBug() == 0U)
        {
            (*alarmCnt)++;
        }
        else
        {
            *alarmCnt = 0U;
        }

        if (*alarmCnt >= SYS_ALARM_AUTO_RECOVER_TICKS)
        {
            *alarmCnt = 0U;
            StateGo(SYSTEM_RUNNING);
        }
    }

    if ((nowMs - lastH2Ms) >= SYS_ALARM_H2_100MS)
    {
        lastH2Ms = nowMs;
        HydrogenControlProcess(&gHydrogenControlState);
    }

    if ((nowMs - lastProtMs) >= SYS_ALARM_PROT_50MS)
    {
        float stackTemperature = PileTempC;
        ProtectionEvalResult protResult;

        lastProtMs = nowMs;
        (void)TemperatureControlStep(&gTemperatureControlState, stackTemperature);
        protResult = ProtRun();
        ProtToState(&protResult);
    }

}

/**
 * @brief 输出状态机心跳 SWO 日志。
 * @param 无。
 * @return 无。
 * @note 只做低频日志节流，不读取或修改状态机控制变量，避免日志逻辑散落在 System_StatusSW() 主体中。
 */
static void SystemTraceHeartbeat(void)
{
    static uint32_t lastHeartbeatTick = 0U; /* 上一次心跳日志 tick，函数内保存，避免状态机维护日志细节。 */
    uint32_t nowTickMs = HAL_GetTick();

    if (safe_time_diff(nowTickMs, lastHeartbeatTick) >= SWO_LOG_HEARTBEAT_INTERVAL_MS)
    {
        lastHeartbeatTick = nowTickMs;
        SWO_LOG_SYS_EVENT("alive",
                          (uint32_t)BAT_realtimeInfo.systemStatus,
                          (uint32_t)System_Start,
                          (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE);
    }
}

/**
 * @brief 输出系统状态和启停命令变化日志。
 * @param 无。
 * @return 无。
 * @note 状态和命令变化只影响 SWO 观测，不参与状态切换判断。
 */
static void SystemTraceStatusChange(void)
{
    static uint8_t lastLoggedStatus = SYS_TRACE_INVALID_U8;   /* 上一次打印的系统状态，初值无效以便上电首帧输出。 */
    static uint8_t lastLoggedStartCmd = SYS_TRACE_INVALID_U8; /* 上一次打印的启停命令，初值无效以便上电首帧输出。 */

    if (lastLoggedStatus != (uint8_t)BAT_realtimeInfo.systemStatus)
    {
        SWO_LOG_SYS_EVENT("state",
                          (uint32_t)lastLoggedStatus,
                          (uint32_t)BAT_realtimeInfo.systemStatus,
                          (uint32_t)System_Start);
        lastLoggedStatus = (uint8_t)BAT_realtimeInfo.systemStatus;
    }

    if (lastLoggedStartCmd != System_Start)
    {
        SWO_LOG_SYS_EVENT("start_cmd",
                          (uint32_t)lastLoggedStartCmd,
                          (uint32_t)System_Start,
                          (uint32_t)BAT_realtimeInfo.systemStatus);
        lastLoggedStartCmd = System_Start;
    }
}

/* 系统主状态机：处理启动、自检、运行、关机、报警和保护。 */
void System_StatusSW(void)
{
    static uint8_t DcStartVolCnt = 0,
                   shutdownCNT = 0, AlarmCnt = 0; /* 状态机分时执行和计数变量 */
    static uint32_t startLastMs = 0U; /* 启动阶段 100ms 节拍，避免再依赖全局 time_100ms 翻转标志。 */
    static uint32_t selfWaitStartMs = 0U; /* 自检结束等待起点，每个等待点独立计时，避免互相污染。 */
    static uint8_t selfWaitOn = 0U;       /* 自检等待激活标志。 */
    static uint32_t shutWaitStartMs = 0U; /* 正常关机完成后回待机的等待起点。 */
    static uint8_t shutWaitOn = 0U;       /* 正常关机等待激活标志。 */
    static uint32_t protWaitStartMs = 0U; /* 保护停机后 DCDC 停止等待起点。 */
    static uint8_t protWaitOn = 0U;       /* 保护停机等待激活标志。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE != 1U)
    ErrorStatus self_Status; /* 自检函数返回状态 */
#endif

    /* 协议层只提交统一动作命令，状态机在这里集中消费，避免 Modbus/CAN 直接改状态。 */
    CmdTask();

    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_STANDBY:
        /* 待机状态：等待开机命令，或执行待机低功耗。 */
        SystemProcessStandbyCommand();
        break;

    case SYSTEM_SELF_TESTING:
        /* 自检状态：按配置检查温度、压力等传感器。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        SystemSkipSelfTestForPowerSupplyMode();
        break;
#else
        self_Status = Pile_TempSensor_Check();
        if (self_Status == ERROR)
        {
            /* 自检失败统一走启动失败出口，确保停输出、锁存故障和 UI 字段一致。 */
            StartFail(UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT);
            break;
        }

        if ((InH2PressProtSW != 0U) && (HasInH2PressSensor() != 0U))
        {
            self_Status = InH2_PressSensor_Check();
            if (self_Status == ERROR)
            {
                /* 自检失败统一走启动失败出口，避免状态机里散落多个失败写法。 */
                StartFail(UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT);
                break;
            }
        }

        if (WaitDone(&selfWaitStartMs, &selfWaitOn, SYS_SELF_TEST_WAIT_MS) != 0U)
        {
            StateGo(SYSTEM_STANDBY);
        }
        break;
#endif

    case SYSTEM_STARTING:
        /* 启动状态：初始化温控，正常模式执行进氢吹扫，电源单测模式跳过氢气流程。 */
        TemperatureControlInit(&gTemperatureControlState);
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        SystemEnterPowerSupplyTestRunning();
#else
    {
        uint32_t nowMs = HAL_GetTick(); /* 启动节拍使用 HAL tick 差值，uint32_t 回绕时仍能正常比较。 */

        SystemSetH2InletValve(1U);
        SystemSetFanDutyPct(SysFanBaseDuty());

        if ((nowMs - startLastMs) >= SYS_START_100MS)
        {
            startLastMs = nowMs;
            if (DcStartVolCnt == 0U)
            {
                if (HydrogenControlStartBlow(&gHydrogenControlState) == SUCCESS)
                {
                    /* 启动吹扫只完成一次；后续如果压力/电压未就绪，只等待条件恢复，不重复重启吹扫流程。 */
                    DcStartVolCnt = 1U;
                }
            }

            if ((DcStartVolCnt != 0U) && (StartReady(DcStartVolCnt) != 0U))
            {
                /* 吹扫、供氢压力和 DCDC 输入电压全部满足后，才允许进入运行态。 */
                StateGo(SYSTEM_RUNNING);
            }
            else if (DcStartVolCnt != 0U)
            {
                /* 吹扫完成后关键条件仍不满足，锁存启动失败，禁止接回管路/电源后自动发电。 */
                StartFail(gStartBlockReason);
            }
            else
            {
                /* 吹扫未完成时继续留在启动阶段，等待下一次 100ms 节拍。 */
            }
        }
    }
#endif
        break;

    case SYSTEM_RUNNING:
        /* 运行状态：正常模式执行氢气、保护、温控和 DCDC 控制；电源单测模式只保留 DCDC/温控必要逻辑。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        SystemProcessPowerSupplyTestRunning();
#else
        SystemProcessNormalRunning();
#endif
        break;

    case SYSTEM_SHUTTING_DOWN:
        /* 关机过渡：正常关机和保护停机共用动作，最终出口由内部关机原因决定。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        SystemFinishPowerSupplyTestShutdown(&shutdownCNT);
        break;
#else
        SystemProcessNormalShutdown(&shutdownCNT,
                                    &DcStartVolCnt);
        break;
#endif

    case SYSTEM_SHUTDOWN:
        if (System_Start == SYS_START_CMD_POWER_ON)
        {
            /*
             * 关机过渡期间锁存的人工重启请求，在正常关机完成态先回待机。
             * 下一轮待机分支会统一清故障字段并进入启动，避免关机动作被中途打断。
             */
            StateGo(SYSTEM_STANDBY);
            break;
        }

        SysFanCool();
        if ((PileTempC <= SysFanOffTempC()) &&
            (WaitDone(&shutWaitStartMs, &shutWaitOn, SYS_SHUTDOWN_TO_STANDBY_WAIT_MS) != 0U))
        {
            SystemRequestDcdcStop();
            SystemSetFanDutyPct(0U);
            StateGo(SYSTEM_STANDBY);
        }
        break;

    case SYSTEM_PROTECT_SHUTDOWN:
        if (System_Start == SYS_START_CMD_POWER_ON)
        {
            /*
             * 保护停机完成后允许人工重启请求回待机，再由待机入口重跑启动流程。
             * 这里不直接跳 STARTING，保证所有开机清故障和启动条件初始化仍走同一入口。
             */
            StateGo(SYSTEM_STANDBY);
            break;
        }

        SysFanCool();

        if (WaitDone(&protWaitStartMs, &protWaitOn, SYS_PROTECT_DCDC_STOP_WAIT_MS) != 0U)
        {
            SystemRequestDcdcStop();
        }
        break;

    case SYSTEM_ALARM:
        SystemProcessAlarm(&AlarmCnt);
        break;

    case SYSTEM_STARTUP_FAILURE:
        ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
        if (System_Start == SYS_START_CMD_POWER_ON)
        {
            /*
             * 启动失败后允许人工再次点开机重试，但不能因为压力/电压自己恢复就自动运行。
             * 重试前先清启动阶段局部标志，保证吹扫和启动条件重新走一遍。
             */
            DcStartVolCnt = 0U;
            startLastMs = HAL_GetTick();
            dcdc_start = 0U;
            SystemRequestDcdcStop();
            SystemSetH2InletValve(0U);
            SystemSetH2OutletValve(0U);
            SystemAcceptPowerOnCommand();
        }
        else
        {
            /* 没有新的人工开机命令时保持启动失败锁存，避免接回管路后自动发电。 */
        }
        break;

    default:
        break;
    }

    SysSlowTask(DcStartVolCnt);
}

/**
 * @brief 加载当前版本固定默认运行参数。
 * @param 无。
 * @return 无。
 * @note 持久化功能暂停期间，温控、风扇分段和真实硬件保护开关都从这里初始化。
 */
static void ParamInitDefault(void)
{
    /* 真实进氢压力保护默认启用，避免参数持久化删除后保护被静默关闭。 */
    InH2PressProtSW = SYS_DEFAULT_PROTECT_SWITCH_ON;
}

/* 初始化实时信息、基础信息、默认运行参数、氢气控制状态和诊断模块。 */
void Init_BAT_Info(void)
{
    memset(&BAT_baseInfo, 0, sizeof(BAT_baseInfo_TypeDef));
    memset(&BAT_realtimeInfo, 0, sizeof(BAT_realtimeInfo_TypeDef));
    ParamInitDefault();
    HydrogenControlInit(&gHydrogenControlState);
    DiagnosticInit();
}
