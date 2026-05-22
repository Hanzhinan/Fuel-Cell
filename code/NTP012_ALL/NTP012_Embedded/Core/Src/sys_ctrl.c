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
#include "adc.h"
#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_prot.h"
#include "tim.h"
#include "usart.h"
#include "flash_helper.h"
#include "ModbusRTU_handle.h"
#include "System_Data.h"
#include "control_diagnostic.h"
#include "hydrogen_control.h"
#include "temperature_control.h"
#include "swo_log.h"

/* 保护阈值索引：0=预警，1=保护关机。 */
#define PROTECT_WARN_INDEX 0U
#define PROTECT_SHUTDOWN_INDEX 1U

/* 当前固定保护阈值，来源于旧 Flash 默认值。 */
#define SYS_PROT_DCDC_TEMP_WARN_C 60
#define SYS_PROT_DCDC_TEMP_SHUTDOWN_C 70
#define SYS_PROT_STACK_TEMP_WARN_C 62
#define SYS_PROT_STACK_TEMP_SHUTDOWN_C 65
#define SYS_PROT_STACK_TEMP_LOW_C 5
#define SYS_PROT_ENV_TEMP_WARN_C 0
#define SYS_PROT_ENV_TEMP_SHUTDOWN_C 0
#define SYS_PROT_ENV_TEMP_LOW_C 0
#define SYS_PROT_H2_CONCENTRATION_WARN 0U
#define SYS_PROT_H2_CONCENTRATION_SHUTDOWN 0U
#define SYS_PROT_STACK_CURRENT_WARN_A 14.0f
#define SYS_PROT_STACK_CURRENT_SHUTDOWN_A 15.0f
#define SYS_PROT_STACK_VOLTAGE_HIGH_WARN_V 50.0f
#define SYS_PROT_STACK_VOLTAGE_HIGH_SHUTDOWN_V 58.0f
#define SYS_PROT_STACK_VOLTAGE_LOW_WARN_V 18.0f
#define SYS_PROT_STACK_VOLTAGE_LOW_SHUTDOWN_V 16.0f
#define SYS_PROT_BOTTLE_H2_PRESSURE_LOW_WARN_KPA 0.0f
#define SYS_PROT_BOTTLE_H2_PRESSURE_LOW_SHUTDOWN_KPA 0.0f
#define SYS_PROT_IN_H2_PRESSURE_HIGH_WARN_KPA 200.0f
#define SYS_PROT_IN_H2_PRESSURE_HIGH_SHUTDOWN_KPA 210.0f
#define SYS_PROT_IN_H2_PRESSURE_LOW_WARN_KPA 120.0f
#define SYS_PROT_IN_H2_PRESSURE_LOW_SHUTDOWN_KPA 110.0f
#define SYS_PROT_LOAD_VOLTAGE_HIGH_WARN_V 70.0f
#define SYS_PROT_LOAD_VOLTAGE_HIGH_SHUTDOWN_V 75.0f
#define SYS_PROT_LOAD_VOLTAGE_LOW_WARN_V 20.0f
#define SYS_PROT_LOAD_VOLTAGE_LOW_SHUTDOWN_V 15.0f
#define SYS_PROT_LOAD_CURRENT_WARN_A 8.0f
#define SYS_PROT_LOAD_CURRENT_SHUTDOWN_A 9.0f

/* 状态机直接控制风扇 PWM 的固定频率，保持旧 25kHz 时序不变。 */
#define SYS_ACTUATOR_FAN_PWM_FREQ_HZ 25000U

/* PWM_SETState() 旧接口使用 char 使能参数，1 表示启动输出。 */
#define SYS_ACTUATOR_PWM_ENABLE ((char)1)

/* 风扇占空比按百分比输入，超过 100 时限幅，避免异常值直接写入 PWM。 */
#define SYS_ACTUATOR_FAN_DUTY_MAX_PCT 100U

/* 正常电堆模式下允许请求 DCDC 启动的输入电压阈值，保持旧 18V 条件不变。 */
#define SYS_NORMAL_DCDC_START_VOLTAGE_V 18.0f

/* 关机流程中 DCDC 软停机已请求标志，沿用旧 bit7 标志位语义。 */
#define SYS_SHUTDOWN_DCDC_SOFT_STOP_DONE_FLAG 0x80U

/* 关机吹扫结束的电堆冷却温度，保持旧 40C 条件不变。 */
#define SYS_SHUTDOWN_COOLING_TEMP_C ((int16_t)40)

/* 关机吹扫超时计数，100 个 100ms tick 约等于 10s。 */
#define SYS_SHUTDOWN_BLOW_TIMEOUT_TICKS 100U

/* 自检完成后的等待时间，保持旧 2000ms 延时不变。 */
#define SYS_SELF_TEST_WAIT_MS 2000U

/* 正常关机后回到待机前的等待时间，保持旧 3000ms 延时不变。 */
#define SYS_SHUTDOWN_TO_STANDBY_WAIT_MS 3000U

/* 保护停机后等待写入 Flash 的时间，保持旧 2000ms 延时不变。 */
#define SYS_PROTECT_FLASH_UPDATE_WAIT_MS 2000U

BAT_realtimeInfo_TypeDef BAT_realtimeInfo; /* 系统实时信息缓存，供通信和 UI 读取 */
BAT_baseInfo_TypeDef BAT_baseInfo; /* 设备基础信息缓存，供通信和 UI 读取 */
IO_TypeDef GEN_CMD; /* 通用控制命令缓存 */
uint16_t HyCylinderCapacity; /* 氢瓶容量参数 */
uint8_t HyControl; /* 氢系统控制标志 */

uint8_t DC_Mode = 0; /* DCDC 工作模式 */

uint8_t sys_error = 0; /* 系统错误标志，0=无错误 */

uint8_t sys_stopping_flag = 0; /* 系统关机流程标志 */

// 系统运行参数
uint32_t LoadPower; /* 负载功率 */
float inH2Pressure, H2Pressure; /* 进氢压力、氢瓶压力 */
float FanSpeed; /* 风扇转速反馈 */
System_ParaTypeDef System_ParaStructure; /* 系统参数缓存 */
Battery_ParaTypeDef Battery_ParaStructure; /* 电池参数缓存 */
int16_t DC_Temperature, Pile_Temperature; /* DCDC 温度、电堆温度 */
uint8_t FanMinSpeed1, FanMinSpeed2, FanMinSpeed3;                                                       /* 风扇分段最小占空比参数 */
float SpeedCurrent1, SpeedCurrent2, SpeedCurrent3;                                                      /* 风扇分段电流阈值参数 */
int16_t PileTargetTempterature;                                                                         /* 电堆目标温度参数 */
float DcDcStartVoltage;                                                                                 /* DCDC 启动输入电压阈值参数 */
float TargetVoltage;                                                                                    /* DCDC 目标电压参数 */
float TargetCurrent;                                                                                    /* DCDC 输入电流目标参数 */
Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num];                                                      /* 吹扫参数 */
int16_t DcTempTHMax[2] = {SYS_PROT_DCDC_TEMP_WARN_C, SYS_PROT_DCDC_TEMP_SHUTDOWN_C};                    /* DCDC 温度阈值，单位 C */
int16_t PileTempTHMax[2] = {SYS_PROT_STACK_TEMP_WARN_C, SYS_PROT_STACK_TEMP_SHUTDOWN_C};                 /* 电堆高温阈值，单位 C */
int16_t PileTempTHMin = SYS_PROT_STACK_TEMP_LOW_C;                                                       /* 电堆低温阈值，单位 C */
int16_t EvnTempTHMax[2] = {SYS_PROT_ENV_TEMP_WARN_C, SYS_PROT_ENV_TEMP_SHUTDOWN_C};                      /* 环境高温阈值，单位 C */
int16_t EvnTempTHMin = SYS_PROT_ENV_TEMP_LOW_C;                                                         /* 环境低温阈值，单位 C */
#if (NTP012_H2_CONCENTRATION_SENSOR_ENABLE != 0U)
uint8_t H2ContentTHMax[2] = {SYS_PROT_H2_CONCENTRATION_WARN, SYS_PROT_H2_CONCENTRATION_SHUTDOWN};        /* 氢浓度阈值，仅真实接入氢浓度/泄漏传感器时启用 */
#else
uint8_t H2ContentTHMax[2] = {0U, 0U};                                                                   /* 当前硬件未接氢浓度/泄漏传感器，阈值固定为 0，避免旧参数误导 UI/诊断 */
#endif
float PileCurrTHMax[2] = {SYS_PROT_STACK_CURRENT_WARN_A, SYS_PROT_STACK_CURRENT_SHUTDOWN_A};             /* 电堆电流上限，单位 A */
float PileVoltTHMax[2] = {SYS_PROT_STACK_VOLTAGE_HIGH_WARN_V, SYS_PROT_STACK_VOLTAGE_HIGH_SHUTDOWN_V};   /* 电堆电压上限，单位 V */
float PileVoltTHMin[2] = {SYS_PROT_STACK_VOLTAGE_LOW_WARN_V, SYS_PROT_STACK_VOLTAGE_LOW_SHUTDOWN_V};     /* 电堆电压下限，单位 V */
float H2PressureTHMin[2] = {SYS_PROT_BOTTLE_H2_PRESSURE_LOW_WARN_KPA, SYS_PROT_BOTTLE_H2_PRESSURE_LOW_SHUTDOWN_KPA}; /* 氢瓶压力下限，单位 kPa */
float InH2PressureTHMax[2] = {SYS_PROT_IN_H2_PRESSURE_HIGH_WARN_KPA, SYS_PROT_IN_H2_PRESSURE_HIGH_SHUTDOWN_KPA};     /* 进氢压力上限，单位 kPa */
float InH2PressureTHMin[2] = {SYS_PROT_IN_H2_PRESSURE_LOW_WARN_KPA, SYS_PROT_IN_H2_PRESSURE_LOW_SHUTDOWN_KPA};       /* 进氢压力下限，单位 kPa */
float LoadVoltTHMax[2] = {SYS_PROT_LOAD_VOLTAGE_HIGH_WARN_V, SYS_PROT_LOAD_VOLTAGE_HIGH_SHUTDOWN_V};     /* 负载电压上限，单位 V */
float LoadVoltTHMin[2] = {SYS_PROT_LOAD_VOLTAGE_LOW_WARN_V, SYS_PROT_LOAD_VOLTAGE_LOW_SHUTDOWN_V};       /* 负载电压下限，单位 V */
float LoadCurrTHMax[2] = {SYS_PROT_LOAD_CURRENT_WARN_A, SYS_PROT_LOAD_CURRENT_SHUTDOWN_A};               /* 负载电流上限，单位 A */
uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW;                                /* 保护开关参数 */
uint8_t System_Start = SYS_START_CMD_NONE;                                                              /* 系统启停控制状态 */
uint16_t motor_vol = 0, motor_cur = 0;                                                                  /* 上位机目标输出电压和输入电流，0.1 单位 */
UiSensorSelfCheckBits ui_sensor_self_check = {0U}; /* UI 字段：传感器自检 bitmask */
uint8_t ui_blow_complete = 0U; /* UI 字段：吹扫完成标志 */
uint8_t ui_dcdc_input_voltage_ok = 0U; /* UI 字段：DCDC 输入电压满足启动条件 */
uint8_t ui_dcdc_start_allowed = 0U; /* UI 字段：DCDC 允许启动 */
uint16_t ui_start_condition_bits = 0U; /* UI 字段：启动条件 bitmask */
uint16_t ui_start_block_reason = UI_START_BLOCK_NONE; /* UI 字段：当前启动阻塞原因 */
uint16_t ui_reset_reason = UI_RESET_REASON_NONE; /* UI 字段：复位/关机来源 */
static HydrogenControlState gHydrogenControlState;       /* 氢气和吹扫控制状态缓存，用于阀状态和定时控制 */
static TemperatureControlState gTemperatureControlState; /* 温控状态缓存，用于风扇 PID 历史量 */
static uint16_t gUiStartBlockReasonLatched = UI_START_BLOCK_NONE; /* 启动失败原因锁存，避免状态跳转后原因丢失 */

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
    if (enable != 0U)
    {
        /* 吹扫或排气阶段给排气阀上电。 */
        HSD_H2out_ctrl_ENABLE;
    }
    else
    {
        /* 非吹扫阶段关闭排气阀，避免持续排气。 */
        HSD_H2out_ctrl_DISABLE;
    }
}

/**
 * @brief 关闭加热膜输出。
 * @param 无。
 * @return 无。
 * @note 当前状态机只在测试状态做关闭动作，暂不新增加热控制策略。
 */
static void SystemDisableHeatingFilm(void)
{
    /* 测试状态退出时强制关闭加热膜，避免旧测试输出保持。 */
    HSD_heat_ctrl_DISABLE;
}

/**
 * @brief 设置风扇 PWM 占空比。
 * @param dutyPct 风扇占空比百分比，超过 100 时自动限幅。
 * @return 无。
 * @note 只集中封装旧 PWM_SETState() 调用，不改变风扇控制策略和 25kHz 输出频率。
 */
static void SystemSetFanDutyPct(uint16_t dutyPct)
{
    uint16_t safeDutyPct = dutyPct;

    if (safeDutyPct > SYS_ACTUATOR_FAN_DUTY_MAX_PCT)
    {
        /* 防御异常调用值，避免超过 PWM 百分比上限。 */
        safeDutyPct = SYS_ACTUATOR_FAN_DUTY_MAX_PCT;
    }

    PWM_SETState(PWM_FAN_ctrl1, SYS_ACTUATOR_FAN_PWM_FREQ_HZ, safeDutyPct, SYS_ACTUATOR_PWM_ENABLE);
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

/* 清理当前硬件未接入的旧保护参数，防止 Flash/CAN 残留值重新进入运行语义。 */
static void SystemSanitizeDisabledHardwareFields(void)
{
#if (NTP012_H2_CYLINDER_SOC_ENABLE == 0U)
    /* 当前硬件没有氢瓶余量/瓶压闭环，因此屏蔽旧氢瓶保护开关和阈值残留。 */
    H2BotPrseeProtSW = 0U;
    HyCylinderCapacity = 0U;
    H2PressureTHMin[0] = 0.0f;
    H2PressureTHMin[1] = 0.0f;
    H2Pressure = 0.0f;
    BAT_realtimeInfo.Hy_SOC = 0U;
#endif

#if (NTP012_H2_CONCENTRATION_SENSOR_ENABLE == 0U)
    /* 当前硬件没有氢浓度/泄漏传感器，因此每轮状态机都强制清零旧保护开关和上报值。 */
    H2ConceProtSW = 0U;
    H2ContentTHMax[0] = 0U;
    H2ContentTHMax[1] = 0U;
    System_ParaStructure.HydrogenContent = 0U;
    BAT_realtimeInfo.H2Concentration = 0U;
#endif
}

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

    return ((inH2Pressure < InH2PressureTHMax[0]) && (inH2Pressure > InH2PressureTHMin[0])) ? 1U : 0U;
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

/* 将 UI 当前故障 bit 映射回代表性统一故障码，用于当前/最近错误码的时间顺序显示。 */
static SystemFaultCode_t SystemMapFaultBitToFaultCode(uint8_t faultBit)
{
    SystemFaultCode_t faultCode = SYSTEM_FAULT_NONE;

    switch (faultBit)
    {
    case SYSTEM_FAULT_BIT_STACK_OV:
        faultCode = SYSTEM_FAULT_STACK_OV_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_STACK_UV:
        faultCode = SYSTEM_FAULT_STACK_UV_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_STACK_OC:
        faultCode = SYSTEM_FAULT_STACK_OC_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_STACK_OT:
        faultCode = SYSTEM_FAULT_STACK_OT_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_STACK_UT:
        faultCode = SYSTEM_FAULT_STACK_UT_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_STACK_TEMP_SENSOR:
        faultCode = SYSTEM_FAULT_STACK_TEMP_SENSOR;
        break;
    case SYSTEM_FAULT_BIT_H2_IN_OP:
        faultCode = SYSTEM_FAULT_H2_IN_OP_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_H2_IN_UP:
        faultCode = SYSTEM_FAULT_H2_IN_UP_PROTECT;
        break;
    case SYSTEM_FAULT_BIT_H2_IN_PRESS_SENSOR:
        faultCode = SYSTEM_FAULT_H2_IN_PRESS_SENSOR;
        break;
    case SYSTEM_FAULT_BIT_DCDC_OVER_V:
        faultCode = SYSTEM_FAULT_DCDC_OVER_V;
        break;
    case SYSTEM_FAULT_BIT_DCDC_OVER_I:
        faultCode = SYSTEM_FAULT_DCDC_OVER_I;
        break;
    case SYSTEM_FAULT_BIT_DCDC_REVERSE_C:
        faultCode = SYSTEM_FAULT_DCDC_REVERSE_C;
        break;
    case SYSTEM_FAULT_BIT_DCDC_OTP:
        faultCode = SYSTEM_FAULT_DCDC_OTP;
        break;
    case SYSTEM_FAULT_BIT_DCDC_INPUT_UV:
        faultCode = SYSTEM_FAULT_DCDC_INPUT_UV;
        break;
    case SYSTEM_FAULT_BIT_DCDC_TIMEOUT:
        faultCode = SYSTEM_FAULT_DCDC_TIMEOUT;
        break;
    case SYSTEM_FAULT_BIT_DCDC_UNKNOWN:
        faultCode = SYSTEM_FAULT_DCDC_UNKNOWN;
        break;
    default:
        faultCode = SYSTEM_FAULT_NONE;
        break;
    }

    return faultCode;
}

/* 同步内外错误码到全局 DCDC/系统接口，便于后续统一接管故障链。 */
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

/* 同步旧保护码和 DCDC 原始错误码到统一 UI 故障出口；只更新上报字段，不直接执行停机动作。 */
static void SystemInterfaceSyncErrorCodes(void)
{
    System_ExternalError_t externalError = (System_ExternalError_t)System_ParaStructure.BugNumber;
    System_ExternalError_t reportExternalError = externalError;
    SystemFaultCode_t externalFaultCode = SYSTEM_FAULT_NONE;
    SystemFaultCode_t dcdcFaultCode = SYSTEM_FAULT_NONE;
    SystemFaultCode_t latestActiveFaultCode = SYSTEM_FAULT_NONE;
    DCDC_Error_t dcdcError = g_sys_data.error_code;
    uint16_t activeFaultBitsLow = gProtectionEvalResult.faultBitsLow;
    uint16_t activeFaultBitsHigh = gProtectionEvalResult.faultBitsHigh;
    uint16_t newFaultBitsLow;
    uint8_t bitIndex;
    uint32_t latestOrder = 0U;
    static uint16_t lastFaultBitsLow = 0U;
    static uint32_t faultTriggerOrder[SYSTEM_FAULT_BIT_COUNT] = {0U};
    static uint32_t faultTriggerSerial = 0U;

    /* 旧保护链仍然优先参与上报；影子保护只补充多故障 bit，不直接执行停机动作。 */
    if (externalError != SYSTEM_EXTERNAL_ERROR_NONE)
    {
        externalFaultCode = SystemMapExternalErrorToFaultCode(externalError);
        activeFaultBitsLow |= SystemGetFaultBitMaskLow(externalFaultCode);
    }
    else if (gProtectionEvalResult.faultCode != 0U)
    {
        reportExternalError = (System_ExternalError_t)gProtectionEvalResult.faultCode;
    }
    else
    {
    }

    if (dcdcError != DCDC_OK)
    {
        dcdcFaultCode = SystemMapDcdcErrorToFaultCode(dcdcError);
        activeFaultBitsLow |= SystemGetFaultBitMaskLow(dcdcFaultCode);
    }

    newFaultBitsLow = (uint16_t)(activeFaultBitsLow & (uint16_t)(~lastFaultBitsLow));

    /* 当前错误码按时间排序：只要某个故障 bit 从 0 变 1，就记录它的触发顺序。 */
    for (bitIndex = 0U; bitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT; bitIndex++)
    {
        uint16_t bitMask = (uint16_t)(1UL << bitIndex);

        if ((newFaultBitsLow & bitMask) != 0U)
        {
            if (faultTriggerSerial < UINT32_MAX)
            {
                faultTriggerSerial++;
            }
            else
            {
                /* 触发序号理论上很难溢出；溢出时重新从 1 开始，避免继续静默回绕。 */
                faultTriggerSerial = 1U;
            }
            faultTriggerOrder[bitIndex] = faultTriggerSerial;
        }

        if ((activeFaultBitsLow & bitMask) == 0U)
        {
            /* 故障消失后清掉该 bit 的触发顺序，避免已恢复故障继续影响当前错误码。 */
            faultTriggerOrder[bitIndex] = 0U;
        }

        if (faultTriggerOrder[bitIndex] > latestOrder)
        {
            latestOrder = faultTriggerOrder[bitIndex];
            latestActiveFaultCode = SystemMapFaultBitToFaultCode(bitIndex);
        }
    }

    g_sys_data.external_error_code = reportExternalError;
    g_sys_data.active_fault_bits_low = activeFaultBitsLow;
    g_sys_data.active_fault_bits_high = activeFaultBitsHigh;
    g_sys_data.active_error_code = latestActiveFaultCode;

    if (latestActiveFaultCode == SYSTEM_FAULT_NONE)
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_NONE;
    }
    else if (SystemGetFaultBitMaskLow(latestActiveFaultCode) >=
             (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_V))
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_DCDC;
    }
    else
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_EXTERNAL;
    }

    /* 等级和保护来源由最新触发的当前错误码推导；完整多故障列表由 bitmask 表示。 */
    g_sys_data.active_error_severity = SystemGetFaultSeverity(latestActiveFaultCode);
    g_sys_data.active_protect_source = SystemGetFaultProtectSource(latestActiveFaultCode);

    if (latestActiveFaultCode != SYSTEM_FAULT_NONE)
    {
        /* 最近错误码表示最近一次出现过的故障，用于故障恢复后的追溯，不表示第二高优先级。 */
        g_sys_data.last_error_code = latestActiveFaultCode;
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
static void UiRefreshStartInterface(uint8_t dcStartVolCnt)
{
    uint16_t conditionBits = 0U; /* 启动条件 bitmask 临时值 */
    uint16_t blockReason = UI_START_BLOCK_NONE; /* 启动阻塞原因临时值 */
    uint8_t inH2PressureOk = 0U; /* 进氢压力就绪状态 */
    float inH2SensorVoltage = 0.0f; /* 进氢压力传感器原始电压 */

    /* 读取压力传感器原始电压，用于自检有效性判断。 */
    inH2SensorVoltage = Get_SC_Voltage(SC_Press_H2);

    ui_sensor_self_check.all = 0U;
    ui_sensor_self_check.bit.stack_temp_ok = UiIsTemperatureValid(Pile_Temperature);
    ui_sensor_self_check.bit.in_h2_pressure_ok = UiIsPressureSensorVoltageValid(inH2SensorVoltage);

#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
    /* 电源单测 DCDC 时没有真实吹扫流程，UI 启动条件按输入电压稳定判断。 */
    ui_dcdc_input_voltage_ok = (DCDC_Voltage_IN >= DCDC_POWER_SUPPLY_START_VOLTAGE_V) ? 1U : 0U;
    ui_blow_complete = 1U;
#else
    /* 正常电堆模式下，启动条件仍沿用电堆电压和吹扫计数。 */
    ui_dcdc_input_voltage_ok = (DCDC_Voltage_IN > 12.0f) ? 1U : 0U;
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

/* 压力采样换算函数，将 ADC 电压换算为压力值。 */
float PressureSamp(uint8_t channel)
{
    float temp;
    temp = Get_SC_Voltage(channel);
    if (temp < 0)
        temp = 0;
    //	temp = (temp * 20 + 1.428f) * 4.374453f;
    temp = 0.10072f * temp + 18.75f;
    return temp;
}

/**
 * @brief 刷新 UI/通信层实时快照，并执行低频诊断日志和保护影子对比。
 * @param lastSensorLogTick SWO 传感器日志上次输出 tick 指针，允许为空；为空时只跳过传感器日志节流。
 * @return 无。
 * @note 本函数由 System_StatusSW() 的 100ms 分支调用，只更新缓存和低频诊断，不执行状态切换。
 */
static void SystemRefreshUiRealtimeSnapshot(uint32_t *lastSensorLogTick)
{
#if (NTP012_H2_CYLINDER_SOC_ENABLE != 0U)
    uint16_t temp = BAT_realtimeInfo.Hy_TotalWh + BAT_realtimeInfo.Hy_CurrentWh;

    if (temp > HyCylinderCapacity)
    {
        BAT_realtimeInfo.Hy_SOC = 0;
    }
    else if (HyCylinderCapacity == 0U)
    {
        BAT_realtimeInfo.Hy_SOC = 0;
    }
    else
    {
        BAT_realtimeInfo.Hy_SOC = (HyCylinderCapacity - temp) * 100 / HyCylinderCapacity;
    }
#else
    /* 当前硬件没有氢瓶余量/瓶压闭环，固定清零，避免旧 SOC 计算误触发氢瓶更换故障。 */
    BAT_realtimeInfo.Hy_SOC = 0U;
#endif

    /* 100ms 快照只读采样缓存和控制状态，不在这里执行状态切换。 */
    Pile_Temperature = (int16_t)Get_SC_Temp(SC_FCtemp);
    inH2Pressure = PressureSamp(SC_Press_H2);
    DC_Temperature = 0;
    System_ParaStructure.ENVtemperature = 0;
    H2Pressure = 0.0f;

#if (NTP012_FAN_TACH_FEEDBACK_ENABLE != 0U)
    /* 只有真实接入测速反馈时才读取 TIM4 输入捕获，避免悬空测速输入形成虚假转速。 */
    FanSpeed = Get_FAN_FG(FAN_FGcount1);
#else
    /* 当前项目只控制风扇 PWM，没有测速反馈闭环，UI 上报 0 表示无测速数据。 */
    FanSpeed = 0.0f;
#endif

    /* 将 DCDC/电堆侧物理量转成旧通信结构使用的 0.1 单位字段。 */
    BAT_realtimeInfo.OutVoltage = (uint16_t)(DCDC_Voltage_IN * 10);
    BAT_realtimeInfo.OutCurrent = (int16_t)(DCDC_Current_IN * 10);
    BAT_realtimeInfo.Temperature = Pile_Temperature;
    BAT_realtimeInfo.DcOutVoltage = (uint16_t)(DCDC_Voltage_OUT * 10);
    BAT_realtimeInfo.DcOutCurrent = (uint16_t)(DCDC_Current_OUT * 10);

    if (lastSensorLogTick != NULL)
    {
        if ((HAL_GetTick() - *lastSensorLogTick) >= 1000U)
        {
            *lastSensorLogTick = HAL_GetTick();
            SWO_LOG_SENSOR_EVENT("temp",
                                 (int32_t)Pile_Temperature,
                                 (int32_t)System_ParaStructure.ENVtemperature,
                                 (int32_t)DC_Temperature);
            SWO_LOG_SENSOR_EVENT("press10",
                                 (int32_t)(inH2Pressure * 10.0f),
                                 (int32_t)(H2Pressure * 10.0f),
                                 (int32_t)FanSpeed);
            SWO_LOG_SENSOR_EVENT("dc10",
                                 (int32_t)(DCDC_Voltage_IN * 10.0f),
                                 (int32_t)(DCDC_Voltage_OUT * 10.0f),
                                 (int32_t)(DCDC_Current_IN * 10.0f));
        }
    }

    /* DCDC 低频日志和保护影子对比保持 100ms 节拍，避免进入高频控制中断。 */
    DCDC_DebugLogTask_100ms();
    ProtectionEval_UpdateTrace();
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

uint8_t PileStableFlag = 0; /* 电堆稳定标志，旧逻辑保留 */
uint32_t PileStartupTime = 0; /* 电堆启动计时，旧逻辑保留 */
static uint8_t dcdc_start = 0U; /* DCDC 待启动标志 */
/* 系统主状态机：处理启动、自检、运行、关机、报警和保护。 */
void System_StatusSW(void)
{
    static uint8_t BlowTimeFlag = 0, DCTimeFlag = 0, DcStartVolCnt = 0, SampleTimeFlag = 0,
                   shutdownCNT = 0, dcdcShutdownDone = 0, AlarmCnt = 0, AlarmTimeFlag = 0, TempTimeFlag = 0; /* 状态机分时执行和计数变量 */
    static uint8_t lastLoggedStatus = 0xFFU; /* SWO 日志用：上一次打印的系统状态 */
    static uint8_t lastLoggedStartCmd = 0xFFU; /* SWO 日志用：上一次打印的启停命令 */
    static uint32_t lastHeartbeatTick = 0U; /* SWO 心跳日志计时，确认无 485 时主循环仍在运行 */
    static uint32_t lastSensorLogTick = 0U; /* SWO 传感器日志计时，避免刷屏 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE != 1U)
    ErrorStatus self_Status; /* 自检函数返回状态 */
#endif

    SystemSanitizeDisabledHardwareFields();

    /* 每个状态机周期先同步诊断快照。 */
    DiagnosticSyncStatus();
    if ((HAL_GetTick() - lastHeartbeatTick) >= SWO_LOG_HEARTBEAT_INTERVAL_MS)
    {
        lastHeartbeatTick = HAL_GetTick();
        SWO_LOG_SYS_EVENT("alive",
                          (uint32_t)BAT_realtimeInfo.systemStatus,
                          (uint32_t)System_Start,
                          (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE);
    }

#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U) && (DCDC_POWER_SUPPLY_LOCAL_START_ENABLE == 1U)
    {
        static uint8_t localStartIssued = 0U; /* 无 485 调试时只自动触发一次开机，避免故障后反复重启。 */

        if ((localStartIssued == 0U) &&
            (BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY) &&
            (System_Start == SYS_START_CMD_NONE) &&
            (HAL_GetTick() >= DCDC_POWER_SUPPLY_LOCAL_START_DELAY_MS))
        {
            System_Start = SYS_START_CMD_POWER_ON;
            localStartIssued = 1U;
            SWO_LOG_SYS_EVENT("local_start",
                              (uint32_t)BAT_realtimeInfo.systemStatus,
                              (uint32_t)System_Start,
                              (uint32_t)DCDC_POWER_SUPPLY_LOCAL_START_DELAY_MS);
        }
    }
#endif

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
    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_STANDBY:
        /* 待机状态：等待开机命令，或执行待机低功耗。 */
        if (System_Start == SYS_START_CMD_POWER_ON)
        {
            SWO_LOG_SYS_EVENT("start_accept",
                              (uint32_t)BAT_realtimeInfo.systemStatus,
                              (uint32_t)SYSTEM_STARTING,
                              (uint32_t)ui_start_block_reason);
            BAT_realtimeInfo.systemStatus = SYSTEM_STARTING;
            gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;
            ui_start_block_reason = UI_START_BLOCK_NONE;
            ui_reset_reason = UI_RESET_REASON_NONE;
            System_Start = SYS_START_CMD_NONE;
        }
        else if (System_Start == SYS_START_CMD_STOP_REQUEST)
        {
            System_Start = SYS_START_CMD_NONE;
        }
        break;

    case SYSTEM_SELF_TESTING:
        /* 自检状态：按配置检查温度、压力等传感器。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        System_ParaStructure.BugNumber = 0U;
        gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;
        ui_start_block_reason = UI_START_BLOCK_NONE;
        ui_reset_reason = UI_RESET_REASON_NONE;
        SWO_LOG_SYS_EVENT("skip_selftest",
                          (uint32_t)BAT_realtimeInfo.systemStatus,
                          (uint32_t)SYSTEM_STANDBY,
                          (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE);
        BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        break;
#else
        self_Status = Pile_TempSensor_Check();
        if (self_Status == ERROR)
        {
            System_ParaStructure.BugNumber = Pile_TempSensor_Error;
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
        SystemSetH2InletValve(0U);
        SystemSetH2OutletValve(0U);
        SystemSetFanDutyPct(30U);
        dcdc_start = 1U;
        DcStartVolCnt = 0U;
        SWO_LOG_SYS_EVENT("test_run",
                          (uint32_t)DCDC_POWER_SUPPLY_TEST_ENABLE,
                          (uint32_t)(DCDC_Voltage_IN * 10.0f),
                          (uint32_t)DCDC_POWER_SUPPLY_START_STABLE_TICKS);
        BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
#else
        SystemSetH2InletValve(1U);
        SystemSetFanDutyPct(30U);

        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            if (HydrogenControlStartBlow(&gHydrogenControlState) != ERROR)
            {
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
            }
        }
#endif
        break;

    case SYSTEM_RUNNING:
        /* 运行状态：正常模式执行氢气、保护、温控和 DCDC 控制；电源单测模式只保留 DCDC/温控必要逻辑。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        if (dcdc_start == 1U)
        {
            /* 输入电压连续达到阈值后才允许启动 DCDC，避免电源/电堆刚建立电压时误启动。 */
            if (DCDC_Voltage_IN >= DCDC_POWER_SUPPLY_START_VOLTAGE_V)
            {
                if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
                {
                    if (DcStartVolCnt < DCDC_POWER_SUPPLY_START_STABLE_TICKS)
                    {
                        DcStartVolCnt++;
                    }

                    if (DcStartVolCnt >= DCDC_POWER_SUPPLY_START_STABLE_TICKS)
                    {
                        SWO_LOG_DCDC_EVENT("start_allowed",
                                           (uint32_t)(DCDC_Voltage_IN * 10.0f),
                                           (uint32_t)DcStartVolCnt,
                                           (uint32_t)DCDC_POWER_SUPPLY_START_STABLE_TICKS);
                        SystemRequestDcdcStart();
                        dcdc_start = 0U;
                        DcStartVolCnt = 0U;
                    }
                }
            }
            else
            {
                DcStartVolCnt = 0U;
            }
        }

        if (Time_JumpEdge(&TempTimeFlag, &time_1sec) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            (void)TemperatureControlStep(&gTemperatureControlState, temp_current);
        }

        if ((System_Start == SYS_START_CMD_STOP_REQUEST) || (DCDC_Fault_num != 0U))
#else
        if (DCDC_Voltage_IN >= SYS_NORMAL_DCDC_START_VOLTAGE_V)
        {
            dcdc_start = 1U;
        }
        if (dcdc_start == 1U)
        {
            SystemRequestDcdcStart();
            dcdc_start = 0U;
        }

        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            HydrogenControlProcess(&gHydrogenControlState);
            Pile_Protect();
        }
        if (Time_JumpEdge(&TempTimeFlag, &time_1sec) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            (void)TemperatureControlStep(&gTemperatureControlState, temp_current);
        }
        if ((System_Start == SYS_START_CMD_STOP_REQUEST) || (DCDC_Fault_num != 0U))
#endif
        {
            if (DCDC_Fault_num != 0U)
            {
                SWO_LOG_PROT_EVENT("dcdc_fault",
                                   (uint32_t)DCDC_Fault_num,
                                   (uint32_t)BAT_realtimeInfo.systemStatus,
                                   (uint32_t)DCDC_Voltage_OUT);
                BAT_realtimeInfo.DcState = 1;
                BAT_realtimeInfo.DcErrFlag = DCDC_Fault_num;
                DiagnosticRecordEvent(kDiagnosticProtectDcdcFault, kDiagnosticSeverityError, DCDC_Fault_num);
                ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
                BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            }

            System_Start = SYS_START_CMD_NONE;
        }
        break;

    case SYSTEM_SHUTTING_DOWN:
        /* 关机状态：正常模式软降流并吹扫，电源单测模式直接停止 DCDC 和输出。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        SWO_LOG_DCDC_EVENT("stop_by_sys",
                           (uint32_t)BAT_realtimeInfo.systemStatus,
                           (uint32_t)DCDC_Fault_num,
                           (uint32_t)ui_reset_reason);
        SystemRequestDcdcStop();
        SystemSetH2InletValve(0U);
        SystemSetH2OutletValve(0U);
        SystemSetFanDutyPct(0U);
        sys_stopping_flag = 0U;
        shutdownCNT = 0U;
        dcdcShutdownDone = 0U;
        DcStartVolCnt = 0U;
        System_Start = SYS_START_CMD_NONE;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
        break;
#else
        if (System_Start == SYS_START_CMD_SOFT_SHUTDOWN)
        {
            SystemRequestDcdcSoftStop();
            System_Start = SYS_START_CMD_NONE;
        }

        if (Time_JumpEdge(&DCTimeFlag, &time_50ms) != 0)
        {
            if ((dcdcShutdownDone & SYS_SHUTDOWN_DCDC_SOFT_STOP_DONE_FLAG) == 0U)
            {
                SystemRequestDcdcSoftStop();
                dcdcShutdownDone |= SYS_SHUTDOWN_DCDC_SOFT_STOP_DONE_FLAG;
                BAT_realtimeInfo.Hy_TotalWh += BAT_realtimeInfo.Hy_CurrentWh;
                BAT_realtimeInfo.Hy_CurrentWh = 0;
                DcStartVolCnt = 0U;
            }
        }

        if ((dcdcShutdownDone & SYS_SHUTDOWN_DCDC_SOFT_STOP_DONE_FLAG) != 0U)
        {
            SystemSetH2InletValve(0U);
            SystemSetFanDutyPct(60U);
            if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
            {
                HydrogenControlShutBlow(&gHydrogenControlState);
                shutdownCNT++;
            }
            if ((Pile_Temperature <= SYS_SHUTDOWN_COOLING_TEMP_C) ||
                (shutdownCNT >= SYS_SHUTDOWN_BLOW_TIMEOUT_TICKS))
            {
                SystemSetFanDutyPct(0U);
                SystemSetH2OutletValve(0U);
                sys_stopping_flag = 0;
                if (sys_error == 0U)
                {
                    BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
                }
                else
                {
                    ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
                    BAT_realtimeInfo.systemStatus = SYSTEM_PROTECT_SHUTDOWN;
                }
                shutdownCNT = 0U;
                dcdcShutdownDone = 0U;
            }
        }
        break;
#endif

    case SYSTEM_SHUTDOWN:
        if (delay_ms(SYS_SHUTDOWN_TO_STANDBY_WAIT_MS) == SUCCESS)
        {
            SystemRequestDcdcStop();
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
            flash_helper_update();
        }
        break;

    case SYSTEM_PROTECT_SHUTDOWN:
        if (delay_ms(SYS_PROTECT_FLASH_UPDATE_WAIT_MS) == SUCCESS)
        {
            SystemRequestDcdcStop();
            flash_helper_update();
        }
        break;

    case SYSTEM_CRITICAL_SHUTDOWN:
        break;

    case SYSTEM_ALARM:
        if (Time_JumpEdge(&AlarmTimeFlag, &time_1sec) != 0)
        {
            if (System_ParaStructure.BugNumber == 0U)
            {
                AlarmCnt++;
            }
            else
            {
                AlarmCnt = 0U;
            }
            if (AlarmCnt >= 10U)
            {
                AlarmCnt = 0U;
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
            }
            Pile_Alarm();
        }
        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            HydrogenControlProcess(&gHydrogenControlState);
        }
        if (Time_JumpEdge(&TempTimeFlag, &time_50ms) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            (void)TemperatureControlStep(&gTemperatureControlState, temp_current);
            Pile_Protect();
        }
        if (DCDC_Fault_num != 0U)
        {
            DiagnosticRecordEvent(kDiagnosticProtectDcdcFault, kDiagnosticSeverityError, DCDC_Fault_num);
            ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        }
        break;

    case SYSTEM_STARTUP_FAILURE:
        ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
        ProtectEnterLP();
        break;

    case SYSTEM_TEST:
        SystemSetH2InletValve(0U);
        SystemSetH2OutletValve(0U);
        SystemDisableHeatingFilm();
        SystemSetFanDutyPct(0U);
        BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        break;

    default:
        break;
    }

    /* 100ms 采样任务：刷新 UI/通信层所需实时量。 */
    if (Time_JumpEdge(&SampleTimeFlag, &time_100ms) != 0)
    {
        SystemRefreshUiRealtimeSnapshot(&lastSensorLogTick);
    }

    UiRefreshStartInterface(DcStartVolCnt);
    SystemInterfaceSyncErrorCodes();
    DiagnosticSyncStatus();
}

/* 初始化实时信息、基础信息、氢气控制状态和诊断模块。 */
void Init_BAT_Info(void)
{
    memset(&BAT_baseInfo, 0, sizeof(BAT_baseInfo_TypeDef));
    memset(&BAT_realtimeInfo, 0, sizeof(BAT_realtimeInfo_TypeDef));
    HydrogenControlInit(&gHydrogenControlState);
    DiagnosticInit();
}

/* 进入休眠模式的旧接口，目前不执行低功耗切换，避免旧 CAN/GPIO 关断动作影响当前 RS485 调试。 */
void EnterSleep(void)
{
    /* 当前版本没有启用 STOP/STANDBY 低功耗流程，保留空入口兼容旧状态机调用。 */
}
