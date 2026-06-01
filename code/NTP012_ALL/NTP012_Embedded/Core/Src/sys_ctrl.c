/**
 * @file sys_ctrl.c
 * @brief 系统主状态机、启动条件刷新、采样缓存和 UI 故障接口同步。
 *
 * 典型调用关系：Init_BAT_Info() 在系统初始化阶段清空状态并初始化氢气/诊断模块；
 * System_StatusSW() 在主循环周期调用，负责状态切换、保护入口调用、DCDC 启停协调
 * 和 Modbus UI 快照字段刷新。DCDC 错误码由 DCDC_TEST_Driver.c 产生，
 * 本文件只负责同步到 UI 故障字段和保护来源。
 */
#include "sys_ctrl.h"

#include <math.h>
#include <string.h>
#include "user.h"
#include "dcConfig.h"
#include "DCDC_TEST_Driver.h"
#include "adc.h"
#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "sys_config.h"
#include "sys_prot.h"
#include "tim.h"
#include "usart.h"
#include "ModbusRTU_handle.h"
#include "System_Data.h"
#include "control_diagnostic.h"
#include "control_limits.h"
#include "hydrogen_control.h"
#include "temperature_control.h"
#include "swo_log.h"

/* 启动阶段风扇固定占空比，保留旧逻辑 30% 输出，暂不改温控策略。 */
#define SYS_STARTING_FAN_DUTY_PCT 30U

/* 关机后冷却风扇固定占空比，避免 DCDC 停止后风扇立刻关闭导致余热上升。 */
#define SYS_SHUTDOWN_FAN_DUTY_PCT 30U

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

/* 旧保护条件影子 bitmask 开关：置 0 可一键回退到 BugNumber 单故障 bitmask。 */
#define SYS_FAULT_BITS_SHADOW_ON 1U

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
Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num];                                                               /* 吹扫参数 */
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
static uint16_t gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;                                                /* 启动失败原因锁存，避免状态跳转后原因丢失 */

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
    BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
}
#endif

/* 判断温度采样值是否处于传感器有效范围。 */
static uint8_t UiIsTemperatureValid(int16_t temperature)
{
    return ((temperature > -40) && (temperature < 150)) ? 1U : 0U;
}

/* 判断压力传感器原始电压是否处于有效范围。 */
static uint8_t UiIsPressureSensorVoltageValid(float voltage)
{
    return ((voltage > PressureVol_L) && (voltage < PressureVol_H)) ? 1U : 0U;
}

/* 判断进氢压力是否满足启动条件；保护开关关闭时直接认为满足。 */
static uint8_t UiIsInH2PressureReady(void)
{
    if (InH2PressProtSW == 0U)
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
    else if (UiIsPressureSensorVoltageValid(inH2PressureVolt) == 0U)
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
        ui_start_block_reason = UI_START_BLOCK_NONE;
        gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;
        return 1U;
    }

    ui_start_block_reason = blockReason;
    gUiStartBlockReasonLatched = blockReason;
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
    System_ExternalError_t faultCode = SYSTEM_EXTERNAL_ERROR_NONE; /* 启动失败映射到旧保护码，保证 UI/保护链仍走旧出口。 */
    DiagnosticProtectId diagId = kDiagnosticProtectNone;          /* 启动失败诊断来源，便于 UI 事件树追溯。 */

    switch (blockReason)
    {
    case UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT:
        faultCode = Pile_TempSensor_Error;
        diagId = kDiagnosticProtectSelfTestPileTemp;
        break;
    case UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT:
        faultCode = InH2_PressSensor_Error;
        diagId = kDiagnosticProtectSelfTestInH2Press;
        break;
    case UI_START_BLOCK_IN_H2_PRESSURE_LOW:
        faultCode = InH2_UP_Error;
        diagId = kDiagnosticProtectInH2UnderPressure;
        break;
    case UI_START_BLOCK_STACK_VOLTAGE_LOW:
    case UI_START_BLOCK_DCDC_NOT_ALLOWED:
        faultCode = Pile_UV_Error;
        diagId = kDiagnosticProtectPileUnderVoltage;
        break;
    default:
        faultCode = SYSTEM_EXTERNAL_ERROR_NONE;
        diagId = kDiagnosticProtectNone;
        break;
    }

    if (faultCode != SYSTEM_EXTERNAL_ERROR_NONE)
    {
        /* 启动失败也写旧 BugNumber，这样当前错误码、多故障 bitmask 和诊断记录保持同一条链。 */
        System_ParaStructure.BugNumber = faultCode;
        ProtBitsMarkCode(faultCode);
        DiagnosticRecordEvent(diagId, kDiagnosticSeverityError, (uint8_t)faultCode);
    }

    /* 启动失败必须断开输出，防止用户接回管路或电源后系统自动发电。 */
    SystemRequestDcdcStop();
    SystemSetH2InletValve(0U);
    SystemSetH2OutletValve(0U);
    System_Start = SYS_START_CMD_NONE;
    ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
    BAT_realtimeInfo.systemStatus = SYSTEM_STARTUP_FAILURE;
}

/* 将旧外部保护/报警码映射为重新排序后的统一 UI 上报码。 */
static SystemFaultCode_t SystemMapExternalErrorToFaultCode(System_ExternalError_t externalError)
{
    SystemFaultCode_t faultCode = SYSTEM_FAULT_NONE;

    /* 旧保护链仍写 System_ParaStructure.BugNumber，这里只做显示层映射，不改变保护动作。 */
    switch (externalError)
    {
    case SYSTEM_EXTERNAL_ERROR_NONE:
        faultCode = SYSTEM_FAULT_NONE;
        break;
    case Pile_OV_Warning:
        faultCode = SYSTEM_FAULT_STACK_OV_WARN;
        break;
    case Pile_OV_Error:
        faultCode = SYSTEM_FAULT_STACK_OV_PROTECT;
        break;
    case Pile_UV_Warning:
        faultCode = SYSTEM_FAULT_STACK_UV_WARN;
        break;
    case Pile_UV_Error:
        faultCode = SYSTEM_FAULT_STACK_UV_PROTECT;
        break;
    case Pile_OC_Warning:
        faultCode = SYSTEM_FAULT_STACK_OC_WARN;
        break;
    case Pile_OC_Error:
        faultCode = SYSTEM_FAULT_STACK_OC_PROTECT;
        break;
    case Pile_OT_Warning:
        faultCode = SYSTEM_FAULT_STACK_OT_WARN;
        break;
    case Pile_OT_Error:
        faultCode = SYSTEM_FAULT_STACK_OT_PROTECT;
        break;
    case Pile_UT_Error:
        faultCode = SYSTEM_FAULT_STACK_UT_PROTECT;
        break;
    case Pile_TempSensor_Error:
        faultCode = SYSTEM_FAULT_STACK_TEMP_SENSOR;
        break;
    case InH2_OP_Warning:
        faultCode = SYSTEM_FAULT_H2_IN_OP_WARN;
        break;
    case InH2_OP_Error:
        faultCode = SYSTEM_FAULT_H2_IN_OP_PROTECT;
        break;
    case InH2_UP_Warning:
        faultCode = SYSTEM_FAULT_H2_IN_UP_WARN;
        break;
    case InH2_UP_Error:
        faultCode = SYSTEM_FAULT_H2_IN_UP_PROTECT;
        break;
    case InH2_PressSensor_Error:
        faultCode = SYSTEM_FAULT_H2_IN_PRESS_SENSOR;
        break;
    default:
        /* 非零未知旧码不能静默吞掉，统一映射到外部未知故障，方便 UI 暴露。 */
        faultCode = SYSTEM_FAULT_EXTERNAL_UNKNOWN;
        break;
    }

    return faultCode;
}

/* 将 DCDC 内部故障码映射为重新排序后的统一 UI 上报码。 */
static SystemFaultCode_t SystemMapDcdcErrorToFaultCode(DCDC_Error_t dcdcError)
{
    SystemFaultCode_t faultCode = SYSTEM_FAULT_NONE;

    /* DCDC 内部仍保留原始错误码，这里只负责 UI/诊断统一显示。 */
    switch (dcdcError)
    {
    case DCDC_OK:
        faultCode = SYSTEM_FAULT_NONE;
        break;
    case DCDC_ERR_OVER_V:
        faultCode = SYSTEM_FAULT_DCDC_OVER_V;
        break;
    case DCDC_ERR_OVER_I:
        faultCode = SYSTEM_FAULT_DCDC_OVER_I;
        break;
    case DCDC_ERR_REVERSE_C:
        faultCode = SYSTEM_FAULT_DCDC_REVERSE_C;
        break;
    case DCDC_ERR_OTP:
        faultCode = SYSTEM_FAULT_DCDC_OTP;
        break;
    case DCDC_ERR_INPUT_UNDER_V:
        faultCode = SYSTEM_FAULT_DCDC_INPUT_UV;
        break;
    case DCDC_ERR_TIMEOUT:
        faultCode = SYSTEM_FAULT_DCDC_TIMEOUT;
        break;
    default:
        faultCode = SYSTEM_FAULT_DCDC_UNKNOWN;
        break;
    }

    return faultCode;
}

/* 清除 UI 当前故障显示态，保留 last_error_code 便于追溯。 */
static void FaultClearCurrent(void)
{
    /*
     * 新一轮开机只清“当前显示故障”，不写 g_sys_data.error_code / DCDC_Fault_num。
     * DCDC 内部错误码由 DCDC 模块或复位命令决定，避免状态机越权清 DCDC 本体状态。
     */
    System_ParaStructure.BugNumber = SYSTEM_EXTERNAL_ERROR_NONE;
    BAT_realtimeInfo.DcState = 0U;
    BAT_realtimeInfo.DcErrFlag = 0U;
    BAT_realtimeInfo.FcuErrCode = 0U;
    g_sys_data.external_error_code = SYSTEM_EXTERNAL_ERROR_NONE;
    g_sys_data.active_error_code = SYSTEM_FAULT_NONE;
    g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_NONE;
    g_sys_data.active_error_severity = 0U;
    g_sys_data.active_protect_source = SYSTEM_PROTECT_SOURCE_NONE;
    g_sys_data.active_fault_bits_low = 0U;
    g_sys_data.active_fault_bits_high = 0U;
    ProtBitsClear();
}

/* 将统一故障码映射成 UI 当前故障 bitmask，报警和保护共用同一类 bit。 */
static uint16_t SystemGetFaultBitMaskLow(SystemFaultCode_t faultCode)
{
    uint16_t faultBitMask = 0U;

    switch (faultCode)
    {
    case SYSTEM_FAULT_STACK_OV_WARN:
    case SYSTEM_FAULT_STACK_OV_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_OV);
        break;
    case SYSTEM_FAULT_STACK_UV_WARN:
    case SYSTEM_FAULT_STACK_UV_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_UV);
        break;
    case SYSTEM_FAULT_STACK_OC_WARN:
    case SYSTEM_FAULT_STACK_OC_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_OC);
        break;
    case SYSTEM_FAULT_STACK_OT_WARN:
    case SYSTEM_FAULT_STACK_OT_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_OT);
        break;
    case SYSTEM_FAULT_STACK_UT_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_UT);
        break;
    case SYSTEM_FAULT_STACK_TEMP_SENSOR:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_TEMP_SENSOR);
        break;
    case SYSTEM_FAULT_H2_IN_OP_WARN:
    case SYSTEM_FAULT_H2_IN_OP_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_H2_IN_OP);
        break;
    case SYSTEM_FAULT_H2_IN_UP_WARN:
    case SYSTEM_FAULT_H2_IN_UP_PROTECT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_H2_IN_UP);
        break;
    case SYSTEM_FAULT_H2_IN_PRESS_SENSOR:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_H2_IN_PRESS_SENSOR);
        break;
    case SYSTEM_FAULT_DCDC_OVER_V:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_V);
        break;
    case SYSTEM_FAULT_DCDC_OVER_I:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_I);
        break;
    case SYSTEM_FAULT_DCDC_REVERSE_C:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_REVERSE_C);
        break;
    case SYSTEM_FAULT_DCDC_OTP:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OTP);
        break;
    case SYSTEM_FAULT_DCDC_INPUT_UV:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_INPUT_UV);
        break;
    case SYSTEM_FAULT_DCDC_TIMEOUT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_TIMEOUT);
        break;
    case SYSTEM_FAULT_DCDC_UNKNOWN:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_UNKNOWN);
        break;
    default:
        faultBitMask = 0U;
        break;
    }

    return faultBitMask;
}

/* 根据统一故障码计算真实事件等级，避免 UI 再混用影子保护等级。 */
static uint8_t SystemGetFaultSeverity(SystemFaultCode_t faultCode)
{
    uint8_t severity = (uint8_t)SYSTEM_FAULT_SEVERITY_FAULT;

    switch (faultCode)
    {
    case SYSTEM_FAULT_NONE:
        severity = (uint8_t)SYSTEM_FAULT_SEVERITY_NONE;
        break;

    case SYSTEM_FAULT_STACK_OV_WARN:
    case SYSTEM_FAULT_STACK_UV_WARN:
    case SYSTEM_FAULT_STACK_OC_WARN:
    case SYSTEM_FAULT_STACK_OT_WARN:
    case SYSTEM_FAULT_H2_IN_OP_WARN:
    case SYSTEM_FAULT_H2_IN_UP_WARN:
        severity = (uint8_t)SYSTEM_FAULT_SEVERITY_WARNING;
        break;

    default:
        /* 非报警类统一码都按故障/保护处理，防止未知码被 UI 当作无故障。 */
        severity = (uint8_t)SYSTEM_FAULT_SEVERITY_FAULT;
        break;
    }

    return severity;
}

/* 根据统一故障码计算真实保护来源，保证错误码、来源、等级来自同一个出口。 */
static uint16_t SystemGetFaultProtectSource(SystemFaultCode_t faultCode)
{
    uint16_t source = (uint16_t)SYSTEM_PROTECT_SOURCE_UNKNOWN;

    switch (faultCode)
    {
    case SYSTEM_FAULT_NONE:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_NONE;
        break;

    case SYSTEM_FAULT_STACK_OV_WARN:
    case SYSTEM_FAULT_STACK_OV_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_STACK_OV;
        break;

    case SYSTEM_FAULT_STACK_UV_WARN:
    case SYSTEM_FAULT_STACK_UV_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_STACK_UV;
        break;

    case SYSTEM_FAULT_STACK_OC_WARN:
    case SYSTEM_FAULT_STACK_OC_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_STACK_OC;
        break;

    case SYSTEM_FAULT_STACK_OT_WARN:
    case SYSTEM_FAULT_STACK_OT_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_STACK_OT;
        break;

    case SYSTEM_FAULT_STACK_UT_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_STACK_UT;
        break;

    case SYSTEM_FAULT_STACK_TEMP_SENSOR:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_STACK_TEMP_SENSOR;
        break;

    case SYSTEM_FAULT_H2_IN_OP_WARN:
    case SYSTEM_FAULT_H2_IN_OP_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_IN_H2_OP;
        break;

    case SYSTEM_FAULT_H2_IN_UP_WARN:
    case SYSTEM_FAULT_H2_IN_UP_PROTECT:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_IN_H2_UP;
        break;

    case SYSTEM_FAULT_H2_IN_PRESS_SENSOR:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_IN_H2_SENSOR;
        break;

    case SYSTEM_FAULT_DCDC_OVER_V:
    case SYSTEM_FAULT_DCDC_OVER_I:
    case SYSTEM_FAULT_DCDC_REVERSE_C:
    case SYSTEM_FAULT_DCDC_OTP:
    case SYSTEM_FAULT_DCDC_INPUT_UV:
    case SYSTEM_FAULT_DCDC_TIMEOUT:
    case SYSTEM_FAULT_DCDC_UNKNOWN:
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_DCDC;
        break;

    default:
        /* 未映射统一码保留 UNKNOWN，方便 UI 暴露而不是静默显示无来源。 */
        source = (uint16_t)SYSTEM_PROTECT_SOURCE_UNKNOWN;
        break;
    }

    return source;
}

/* 同步真实旧保护码和 DCDC 原始错误码到统一 UI 故障出口；影子保护只保留在对比结果中。 */
static void FaultSync(void)
{
    System_ExternalError_t externalError = (System_ExternalError_t)System_ParaStructure.BugNumber;
    System_ExternalError_t reportExternalError = externalError;
    SystemFaultCode_t externalFaultCode = SYSTEM_FAULT_NONE;
    SystemFaultCode_t dcdcFaultCode = SYSTEM_FAULT_NONE;
    SystemFaultCode_t primaryFaultCode = SYSTEM_FAULT_NONE;
    uint16_t dcdcDisplayFault = BAT_realtimeInfo.DcErrFlag;
    uint16_t activeFaultBitsLow = 0U;
    uint16_t activeFaultBitsHigh = 0U;
    static uint16_t lastFaultBitsLow = 0U;

#if (SYS_FAULT_BITS_SHADOW_ON != 0U)
    /* 影子 bitmask 只补充“当前存在的多故障列表”，不决定主故障和保护动作。 */
    activeFaultBitsLow |= gProtFaultBitsLow;
#endif

    /* UI 当前主故障仍以真实旧保护链 BugNumber 为准，避免影子统计影响演示版本。 */
    if (externalError != SYSTEM_EXTERNAL_ERROR_NONE)
    {
        externalFaultCode = SystemMapExternalErrorToFaultCode(externalError);
        activeFaultBitsLow |= SystemGetFaultBitMaskLow(externalFaultCode);
        primaryFaultCode = externalFaultCode;
    }
    else
    {
        /* 没有真实旧保护码时保持无外部主故障；影子 bit 只用于 UI 多故障列表。 */
    }

    if (dcdcDisplayFault != 0U)
    {
        /*
         * DCDC 当前显示故障只看保护服务锁存的 DcErrFlag。
         * 原始 g_sys_data.error_code 可能是上一轮残留，不能直接作为当前 UI 故障。
         */
        dcdcFaultCode = SystemMapDcdcErrorToFaultCode((DCDC_Error_t)dcdcDisplayFault);
        activeFaultBitsLow |= SystemGetFaultBitMaskLow(dcdcFaultCode);
        if (primaryFaultCode == SYSTEM_FAULT_NONE)
        {
            /* 外部旧保护没有主故障时，DCDC 原始故障作为当前主故障。 */
            primaryFaultCode = dcdcFaultCode;
        }
    }

    g_sys_data.external_error_code = reportExternalError;
    g_sys_data.active_fault_bits_low = activeFaultBitsLow;
    g_sys_data.active_fault_bits_high = activeFaultBitsHigh;
    g_sys_data.active_error_code = primaryFaultCode;

    if (primaryFaultCode == SYSTEM_FAULT_NONE)
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_NONE;
    }
    else if (SystemGetFaultBitMaskLow(primaryFaultCode) >=
             (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_V))
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_DCDC;
    }
    else
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_EXTERNAL;
    }

    /* 等级和保护来源由主故障推导；完整多故障列表由 bitmask 表示。 */
    g_sys_data.active_error_severity = SystemGetFaultSeverity(primaryFaultCode);
    g_sys_data.active_protect_source = SystemGetFaultProtectSource(primaryFaultCode);

    if (primaryFaultCode != SYSTEM_FAULT_NONE)
    {
        /* 最近错误码表示最近一次出现过的主故障，用于故障恢复后的追溯，不表示第二高优先级。 */
        g_sys_data.last_error_code = primaryFaultCode;
    }

    if ((lastFaultBitsLow == 0U) &&
        (activeFaultBitsLow != 0U) &&
        (g_sys_data.protection_trigger_count < UINT16_MAX))
    {
        g_sys_data.protection_trigger_count++;
    }

    lastFaultBitsLow = activeFaultBitsLow;
}

/* 刷新 UI 启动条件、自检 bitmask 和启动阻塞原因。 */
static void StartSync(uint8_t dcStartVolCnt)
{
    uint16_t conditionBits = 0U;                                       /* 启动条件 bitmask 临时值 */
    uint16_t blockReason = UI_START_BLOCK_NONE;                        /* 启动阻塞原因临时值 */
    uint16_t inputVoltage10x = ControlLimits_GetDcdcInputVoltage10x(); /* DCDC 输入电压，单位 0.1V，用于统一启动限制。 */
    uint8_t inH2PressureOk = 0U;                                       /* 进氢压力就绪状态 */
    float inH2SensorVoltage = 0.0f;                                    /* 进氢压力传感器原始电压 */

    /* 直接读取 ADC 慢速任务更新的压力传感器电压缓存，不再通过包装函数转发。 */
    inH2SensorVoltage = inH2PressureVolt;

    ui_sensor_self_check.all = 0U;
    ui_sensor_self_check.bit.stack_temp_ok = UiIsTemperatureValid(Pile_Temperature);
    ui_sensor_self_check.bit.in_h2_pressure_ok = UiIsPressureSensorVoltageValid(inH2SensorVoltage);

#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
    /* 电源单测 DCDC 时没有真实吹扫流程，UI 启动条件按 15.0V~30.0V 共用输入范围判断。 */
    ui_dcdc_input_voltage_ok =
        (ControlLimits_CheckDcdcInputVoltage10x(inputVoltage10x) == CONTROL_LIMIT_RESULT_OK) ? 1U : 0U;
    ui_blow_complete = 1U;
#else
    /* 正常电堆模式按文档允许 15.0V~18.0V 额定工作区启动，仍限制高于 30.0V 的开路/异常输入。 */
    ui_dcdc_input_voltage_ok =
        (ControlLimits_CheckDcdcInputVoltage10x(inputVoltage10x) == CONTROL_LIMIT_RESULT_OK) ? 1U : 0U;
    ui_blow_complete = (dcStartVolCnt != 0U) ? 1U : 0U;
#endif
    inH2PressureOk = UiIsInH2PressureReady();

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
        else if ((InH2PressProtSW != 0U) && (ui_sensor_self_check.bit.in_h2_pressure_ok == 0U))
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
        if (gUiStartBlockReasonLatched != UI_START_BLOCK_NONE)
        {
            blockReason = gUiStartBlockReasonLatched;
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
        gUiStartBlockReasonLatched = blockReason;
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
    static uint8_t sampleTimeFlag = 0U; /* 100ms 慢任务边沿标志，只服务 UI/故障/SWO 调度。 */

    if (Time_JumpEdge(&sampleTimeFlag, &time_100ms) != 0)
    {
        UiTask(dcStartVolCnt);
        FaultTask();
        SwoTask();
    }
}

/* 非阻塞延时函数，多次调用后达到指定时间才返回 SUCCESS。 */
ErrorStatus delay_ms(uint32_t ms)
{
    static uint32_t delay_start_time = 0;
    static uint8_t in_delay = 0;
    uint32_t current_time = HAL_GetTick();

    if (!in_delay)
    {
        // 首次进入延时，记录起始时间
        delay_start_time = current_time;
        in_delay = 1;
        return ERROR; // 延时尚未完成
    }

    uint32_t elapsed_time = safe_time_diff(current_time, delay_start_time);

    if (elapsed_time >= ms)
    {
        in_delay = 0; // 延时完成后复位状态
        return SUCCESS;
    }
    else
    {
        return ERROR;
    }
}

/* 保护关机后的低功耗入口，当前保留复位/休眠注释逻辑。 */
static void ProtectEnterLP(void)
{
    //	__HAL_RCC_PWR_CLK_ENABLE();
    //	HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN1);
    //	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
    //	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
    //	HAL_PWR_EnterSTANDBYMode();
}

/* 测试脉冲使用的 TIM1 GPIO 复用初始化。 */
void TIM1_Base_MspInit(TIM_HandleTypeDef *tim_baseHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    /* TIM1 clock enable */
    __HAL_RCC_TIM1_CLK_ENABLE();

    __HAL_RCC_GPIOE_CLK_ENABLE();
    /**TIM1 GPIO Configuration
    PE15     ------> TIM1_BKIN
    */
    GPIO_InitStruct.Pin = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF1_TIM1;
    HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

    /* TIM1 interrupt Init */
    HAL_NVIC_SetPriority(TIM1_BRK_TIM9_IRQn, 0, 1);
    HAL_NVIC_EnableIRQ(TIM1_BRK_TIM9_IRQn);
}

/* 释放 TIM1 和相关 GPIO 复用配置。 */
void TIM1_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
{
    __HAL_RCC_TIM1_CLK_DISABLE();
    /* USER CODE BEGIN TIM1_MspDeInit 1 */
    /* TIM1 interrupt Deinit */
    HAL_NVIC_DisableIRQ(TIM1_BRK_TIM9_IRQn);
    HAL_GPIO_DeInit(GPIOE, GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14);
}

/* 旧低功耗整口复位逻辑已废弃，运行中不能反初始化全部 GPIO。 */
void gpio_reset(void)
{
    return;
}

uint8_t PileStableFlag = 0;     /* 电堆稳定标志，旧逻辑保留 */
uint32_t PileStartupTime = 0;   /* 电堆启动计时，旧逻辑保留 */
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
                      (uint32_t)ui_start_block_reason);

    /* 新一轮启动开始时清掉上一轮阻塞/复位原因，避免 UI 继续显示旧失败原因。 */
    BAT_realtimeInfo.systemStatus = SYSTEM_STARTING;
    FaultClearCurrent();
    gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;
    ui_start_block_reason = UI_START_BLOCK_NONE;
    ui_reset_reason = UI_RESET_REASON_NONE;
    System_Start = SYS_START_CMD_NONE;
}

/**
 * @brief 处理待机态的启停命令。
 * @param 无。
 * @return 无。
 * @note 待机态只接受开机命令；停止命令只清掉旧命令缓存，避免影响下一次开机。
 */
static void SystemProcessStandbyCommand(void)
{
    switch ((System_ExternalError_t)System_ParaStructure.BugNumber)
    {
    case Pile_UV_Warning:
    case Pile_UV_Error:
    case InH2_UP_Warning:
    case InH2_UP_Error:
        /*
         * 这几类保护只能由运行/报警态保护链产生。
         * 回到待机后如果仍残留，说明它已经不是当前故障，必须从源头清掉，不能只做 UI 过滤。
         */
        System_ParaStructure.BugNumber = SYSTEM_EXTERNAL_ERROR_NONE;
        ProtBitsClear();
        BAT_realtimeInfo.FcuErrCode = 0U;
        sys_error = 0U;
        break;

    default:
        break;
    }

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
    FaultClearCurrent();
    gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;
    ui_start_block_reason = UI_START_BLOCK_NONE;
    ui_reset_reason = UI_RESET_REASON_NONE;
    SWO_LOG_SYS_EVENT("skip_selftest",
                      (uint32_t)BAT_realtimeInfo.systemStatus,
                      (uint32_t)SYSTEM_STANDBY,
                      (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE);
    BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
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
    SystemSetFanDutyPct(SYS_STARTING_FAN_DUTY_PCT);
    /* 进入运行态时不立即启动 DCDC，下一轮运行任务通过输入电压边界后再发启动请求。 */
    dcdc_start = 0U;
    SWO_LOG_SYS_EVENT("test_run",
                      (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE,
                      (uint32_t)(DCDC_Voltage_IN * 10.0f),
                      (uint32_t)System_Start);
    BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
}

/**
 * @brief 电源单测模式下处理运行态任务。
 * @param 无。
 * @return 无。
 * @note 本函数只保留 DCDC 启动请求、100ms 温控、停机命令和 DCDC 故障处理，不执行氢气流程和电堆保护。
 */
static void SystemProcessPowerSupplyTestRunning(void)
{
    static uint32_t lastTempMs = 0U; /* 电源单测温控上次执行时间，函数内保存，避免向业务函数传节拍 flag。 */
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

    if ((nowMs - lastTempMs) >= SYS_RUN_100MS)
    {
        float stackTemperature = PileTempC;

        lastTempMs = nowMs;
        /* 电源单测下保护服务只同步 DCDC 故障，不检查电堆/进氢条件。 */
        (void)ProtRun();
        /* 电源单测下温控也按运行态 100ms 调度，节拍判断留在状态机层，业务函数只处理温度控制。 */
        (void)TemperatureControlStep(&gTemperatureControlState, stackTemperature);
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

        lastRunMs = nowMs;
        /* 运行态 100ms 节拍统一调度供氢、保护和温控，业务函数不再接收节拍 flag。 */
        HydrogenControlProcess(&gHydrogenControlState);
        (void)ProtRun();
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
 * @note 外部状态机只请求一次 DCDC_SoftStop()，软停机过程交给 DCDC 内部执行；这里继续处理关机吹扫、冷却和保护停机判定。
 */
static void SystemProcessNormalShutdown(uint8_t *shutdownCnt,
                                        uint8_t *dcStartVolCnt)
{
    static uint32_t lastBlowMs = 0U; /* 关机吹扫上次执行时间，避免继续传 100ms 节拍 flag。 */
    uint32_t nowMs = HAL_GetTick();  /* 当前系统毫秒计数，uint32_t 差值写法可兼容 HAL tick 回绕。 */

    if ((shutdownCnt == NULL) || (dcStartVolCnt == NULL))
    {
        /* 指针异常说明状态机调用错误，直接返回，避免破坏关机计数和停机标志。 */
        return;
    }

    if (System_Start == SYS_START_CMD_SOFT_SHUTDOWN)
    {
        /* 正常停机先请求 DCDC 软停机，避免直接切断导致输出突变。 */
        SystemRequestDcdcSoftStop();
        System_Start = SYS_START_CMD_NONE;
        *dcStartVolCnt = 0U;
    }

    SystemSetH2InletValve(0U);
    SystemSetFanDutyPct(SYS_SHUTDOWN_FAN_DUTY_PCT);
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
        /* 吹扫结束后先关排氢阀，但继续保留 30% 风扇给电堆/DCDC 余热降温。 */
        SystemSetH2OutletValve(0U);
    }

    if (PileTempC <= (float)TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C)
    {
        SystemSetFanDutyPct(0U);
        SystemSetH2OutletValve(0U);
        sys_stopping_flag = 0U;
        if (sys_error == 0U)
        {
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
        }
        else
        {
            /* 旧保护停机路径保留保护复位原因，供 UI 区分正常关机和保护关机。 */
            ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
            BAT_realtimeInfo.systemStatus = SYSTEM_PROTECT_SHUTDOWN;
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
        if (System_ParaStructure.BugNumber == 0U)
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
            BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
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

        lastProtMs = nowMs;
        (void)TemperatureControlStep(&gTemperatureControlState, stackTemperature);
        (void)ProtRun();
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
#if (DCDC_POWER_SUPPLY_TEST_ENABLE != 1U)
    ErrorStatus self_Status; /* 自检函数返回状态 */
#endif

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
            System_ParaStructure.BugNumber = Pile_TempSensor_Error;
            ProtBitsMarkCode(Pile_TempSensor_Error);
            DiagnosticRecordEvent(kDiagnosticProtectSelfTestPileTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
            gUiStartBlockReasonLatched = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
            ui_start_block_reason = gUiStartBlockReasonLatched;
            goto error;
        }

        if (InH2PressProtSW != 0U)
        {
            self_Status = InH2_PressSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = InH2_PressSensor_Error;
                ProtBitsMarkCode(InH2_PressSensor_Error);
                DiagnosticRecordEvent(kDiagnosticProtectSelfTestInH2Press, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
                gUiStartBlockReasonLatched = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
                ui_start_block_reason = gUiStartBlockReasonLatched;
                goto error;
            }
        }

        if (delay_ms(SYS_SELF_TEST_WAIT_MS) == SUCCESS)
        {
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        }
        break;

    error:
        ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
        BAT_realtimeInfo.systemStatus = SYSTEM_STARTUP_FAILURE;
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
        SystemSetFanDutyPct(SYS_STARTING_FAN_DUTY_PCT);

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
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
            }
            else if (DcStartVolCnt != 0U)
            {
                /* 吹扫完成后关键条件仍不满足，锁存启动失败，禁止接回管路/电源后自动发电。 */
                StartFail(ui_start_block_reason);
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
        /* 关机状态：正常模式软降流并吹扫，电源单测模式直接停止 DCDC 和输出。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        SystemFinishPowerSupplyTestShutdown(&shutdownCNT);
        break;
#else
        SystemProcessNormalShutdown(&shutdownCNT,
                                    &DcStartVolCnt);
        break;
#endif

    case SYSTEM_SHUTDOWN:
        if (delay_ms(SYS_SHUTDOWN_TO_STANDBY_WAIT_MS) == SUCCESS)
        {
            SystemRequestDcdcStop();
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        }
        break;

    case SYSTEM_PROTECT_SHUTDOWN:
        if (PileTempC > (float)TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C)
        {
            /* 保护停机后仍按 30% 冷却，直到电堆温度低于温控目标温度。 */
            SystemSetFanDutyPct(SYS_SHUTDOWN_FAN_DUTY_PCT);
        }
        else
        {
            /* 温度已低于目标值后再关闭风扇，避免关机瞬间余热导致温度回升。 */
            SystemSetFanDutyPct(0U);
        }

        if (delay_ms(SYS_PROTECT_DCDC_STOP_WAIT_MS) == SUCCESS)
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
            ProtectEnterLP();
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
