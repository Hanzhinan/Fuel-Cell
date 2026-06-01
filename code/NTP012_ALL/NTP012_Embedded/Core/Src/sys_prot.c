/**
 * @file sys_prot.c
 * @brief 实现电堆保护、自检、报警清除和保护链替代入口。
 *
 * 调用关系：System_StatusSW() 在运行和报警状态周期调用 ProtRun()；
 * 自检阶段调用 Pile_TempSensor_Check()、InH2_PressSensor_Check()；
 * DCDC 运行保护由 DCDC_TEST_Driver 内部错误码负责，本文件只读取该错误码上报 UI，
 * 不直接控制 DCDC PWM。
 */
#include "sys_prot.h"

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "dcConfig.h"
#include "control_diagnostic.h"
#include "System_Data.h"
#include "swo_log.h"

volatile ProtectionEvalResult gProtectionEvalResult = {0U}; /* 新保护评估层当前结果，供 Keil Watch/UI 调试查看 */
volatile uint16_t gProtFaultBitsLow = 0U; /* 旧保护条件影子 bitmask，只上报 UI，不参与旧保护动作 */

/* 报警恢复检查周期，保持旧 SYSTEM_ALARM 中 1s 调用节奏。 */
#define PROT_ALARM_CLEAR_PERIOD_MS 1000U

typedef struct
{
    uint16_t internalDcdcFault; /* DCDC 内部状态机错误码 */
    float dcdcVoltageIn;        /* DCDC 输入/电堆电压，单位 V */
    float dcdcCurrentIn;        /* DCDC 输入/电堆电流，单位 A */
    int16_t pileTemperature;    /* 电堆温度，单位 degC */
    float inH2PressureValue;    /* 进氢压力，单位按原阈值 */
} ProtectionEvalInput;

static uint16_t ProtectionEval_GetFaultBitFromExternalCode(uint16_t faultCode);
static uint16_t ProtectionEval_GetFaultBitFromDcdcCode(uint16_t dcdcFaultCode);
static DiagnosticProtectId ProtGetDiagId(uint16_t faultCode);
static void ProtAlarmRun(void);
static void ProtApplyDcdcFault(const ProtectionEvalResult *result);
static void ProtPublishResult(const ProtectionEvalResult *result);
static void ProtApplyFault(const ProtectionEvalResult *result);

/* 读取当前 DCDC 原始故障码：新 DCDC 接口优先，旧全局码只作为兼容兜底。 */
static uint16_t ProtGetDcdcFault(void)
{
    uint16_t dcdcFault = (uint16_t)g_sys_data.error_code;

#if (PROT_DCDC_FAULT_INJECT_ENABLE != 0U)
    /*
     * 调试注入只验证“DCDC 原始故障 -> 统一故障码 -> UI/Modbus”的上报链路。
     * 该路径不写 DCDC_TEST_Driver.c，也不改变 DCDC 内部保护和 PWM 控制。
     */
    dcdcFault = (uint16_t)PROT_DCDC_FAULT_INJECT_CODE;
#else
    if ((dcdcFault == (uint16_t)DCDC_OK) && (DCDC_Fault_num != 0U))
    {
        /* 旧全局码仍可能被历史路径写入，兜底上报但不反向改写 DCDC 内部状态。 */
        dcdcFault = (uint16_t)DCDC_Fault_num;
    }
#endif

    return dcdcFault;
}

/* 镜像旧保护写 BugNumber 的动作：记录结果，但不修改状态机或硬件输出。 */
static void ProtectionEval_SetMirrorFault(ProtectionEvalResult *result,
                                          uint16_t faultCode,
                                          uint8_t severity,
                                          uint8_t source,
                                          uint8_t action)
{
    if (result == NULL)
    {
        return;
    }

    result->faultBitsLow |= ProtectionEval_GetFaultBitFromExternalCode(faultCode);

    /*
     * 旧保护语义遇到二级保护会立即 return。
     * 这里不能让后面的一级报警覆盖前面的二级保护，否则主故障码会被低等级故障冲掉。
     */
    if ((action > result->action) ||
        ((action == result->action) &&
         ((action < PROTECTION_ACTION_SHUTDOWN_SYSTEM) || (result->faultCode == 0U))))
    {
        /*
         * 同级报警允许后面的分支覆盖，保持旧逻辑继续往下扫的行为；
         * 同级保护不再覆盖，因为旧保护遇到第一个二级保护会立即退出。
         */
        result->faultCode = faultCode;
        result->source = source;
    }

    if (severity > result->severity)
    {
        result->severity = severity;
    }

    if (action > result->action)
    {
        result->action = action;
    }
}

/* 将旧保护/报警码映射成 UI 多故障 bit；报警和保护共用同一类 bit。 */
static uint16_t ProtectionEval_GetFaultBitFromExternalCode(uint16_t faultCode)
{
    uint16_t faultBitMask = 0U;

    switch (faultCode)
    {
    case Pile_OV_Warning:
    case Pile_OV_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_OV);
        break;
    case Pile_UV_Warning:
    case Pile_UV_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_UV);
        break;
    case Pile_OC_Warning:
    case Pile_OC_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_OC);
        break;
    case Pile_OT_Warning:
    case Pile_OT_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_OT);
        break;
    case Pile_UT_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_UT);
        break;
    case Pile_TempSensor_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_STACK_TEMP_SENSOR);
        break;
    case InH2_OP_Warning:
    case InH2_OP_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_H2_IN_OP);
        break;
    case InH2_UP_Warning:
    case InH2_UP_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_H2_IN_UP);
        break;
    case InH2_PressSensor_Error:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_H2_IN_PRESS_SENSOR);
        break;
    default:
        faultBitMask = 0U;
        break;
    }

    return faultBitMask;
}

/* 将 DCDC 原始错误码映射成 UI 多故障 bit。 */
static uint16_t ProtectionEval_GetFaultBitFromDcdcCode(uint16_t dcdcFaultCode)
{
    uint16_t faultBitMask = 0U;

    switch (dcdcFaultCode)
    {
    case DCDC_ERR_OVER_V:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_V);
        break;
    case DCDC_ERR_OVER_I:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_I);
        break;
    case DCDC_ERR_REVERSE_C:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_REVERSE_C);
        break;
    case DCDC_ERR_OTP:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OTP);
        break;
    case DCDC_ERR_INPUT_UNDER_V:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_INPUT_UV);
        break;
    case DCDC_ERR_TIMEOUT:
        faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_TIMEOUT);
        break;
    default:
        if (dcdcFaultCode != 0U)
        {
            faultBitMask = (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_UNKNOWN);
        }
        break;
    }

    return faultBitMask;
}

/* 递增旧保护计数器的低 4 位，并在最大值处饱和，避免影子保护持续故障时计数回绕导致 UI 闪烁。 */
static uint8_t ProtectionEval_IncrementLowNibble(uint8_t counter)
{
    uint8_t nextCounter = (uint8_t)(counter & 0x0FU);

    if (nextCounter < 0x0FU)
    {
        nextCounter++;
    }

    return nextCounter;
}

/* 按旧电堆保护语义和 DCDC 内部错误码做评估；只计算，不直接操作硬件。 */
static ProtectionEvalResult ProtectionEval_EvaluateInput(const ProtectionEvalInput *input)
{
    static uint8_t pileVoltTH = 0U;
    static uint8_t pileCurrTH = 0U;
    static uint8_t pileTempTH = 0U;
    static uint8_t inH2PressureTH = 0U;
    ProtectionEvalResult result = {0U}; /* 本次评估输出结果 */

    if (input == NULL)
    {
        return result;
    }

    /* DCDC_Fault_num 属于旧状态机外层保护入口；这里仅同步到影子 DCDC 故障码。 */
    if (input->internalDcdcFault != 0U)
    {
        result.dcdcFaultCode = input->internalDcdcFault;
        result.faultBitsLow |= ProtectionEval_GetFaultBitFromDcdcCode(input->internalDcdcFault);
        result.severity = 2U;
        result.source = 13U;
        result.action = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
    }

    /* 以下逻辑镜像旧电堆保护：保留连续计数阈值，但不写 System_Start / sys_error。 */
    if (input->dcdcVoltageIn >= SYS_PROT_STACK_VOLTAGE_HIGH_SHUTDOWN_V)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x80U;
        }
    }
    else if (input->dcdcVoltageIn >= SYS_PROT_STACK_VOLTAGE_HIGH_WARN_V)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x40U;
        }
    }
    else if (input->dcdcVoltageIn <= SYS_PROT_STACK_VOLTAGE_LOW_SHUTDOWN_V)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x20U;
        }
    }
    else if (input->dcdcVoltageIn <= SYS_PROT_STACK_VOLTAGE_LOW_WARN_V)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x10U;
        }
    }
    else
    {
        pileVoltTH = 0U;
    }

    /* 影子层不会像旧保护一样切换到关机状态，因此触发后不能清计数；
       只有采样恢复到正常范围时，才在上面的正常分支清零，避免 UI 故障闪烁。 */
    if (pileVoltTH >= 0x82U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_OV_Error, 2U, 1U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (pileVoltTH >= 0x42U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_OV_Warning, 1U, 1U, PROTECTION_ACTION_WARNING);
    }
    else if (pileVoltTH >= 0x22U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_UV_Error, 2U, 2U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (pileVoltTH >= 0x12U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_UV_Warning, 1U, 2U, PROTECTION_ACTION_WARNING);
    }
    else
    {
    }

    if (input->dcdcCurrentIn >= SYS_PROT_STACK_CURRENT_SHUTDOWN_A)
    {
        pileCurrTH = ProtectionEval_IncrementLowNibble(pileCurrTH);
        if (pileCurrTH >= 2U)
        {
            pileCurrTH |= 0x80U;
        }
    }
    else if (input->dcdcCurrentIn >= SYS_PROT_STACK_CURRENT_WARN_A)
    {
        pileCurrTH = ProtectionEval_IncrementLowNibble(pileCurrTH);
        if (pileCurrTH >= 2U)
        {
            pileCurrTH |= 0x40U;
        }
    }
    else
    {
        pileCurrTH = 0U;
    }

    if (pileCurrTH >= 0x82U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_OC_Error, 2U, 3U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (pileCurrTH >= 0x42U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_OC_Warning, 1U, 3U, PROTECTION_ACTION_WARNING);
    }
    else
    {
    }

    if (input->pileTemperature >= SYS_PROT_STACK_TEMP_SHUTDOWN_C)
    {
        pileTempTH = ProtectionEval_IncrementLowNibble(pileTempTH);
        if (pileTempTH >= 11U)
        {
            pileTempTH |= 0x80U;
        }
    }
    else if (input->pileTemperature >= SYS_PROT_STACK_TEMP_WARN_C)
    {
        pileTempTH = ProtectionEval_IncrementLowNibble(pileTempTH);
        if (pileTempTH >= 11U)
        {
            pileTempTH |= 0x40U;
        }
    }
    else if (input->pileTemperature <= SYS_PROT_STACK_TEMP_LOW_C)
    {
        pileTempTH = ProtectionEval_IncrementLowNibble(pileTempTH);
        if (pileTempTH >= 11U)
        {
            pileTempTH |= 0x20U;
        }
    }
    else
    {
        pileTempTH = 0U;
    }

    if (pileTempTH >= 0x82U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_OT_Error, 2U, 4U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (pileTempTH >= 0x42U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_OT_Warning, 1U, 4U, PROTECTION_ACTION_WARNING);
    }
    else if (pileTempTH >= 0x22U)
    {
        ProtectionEval_SetMirrorFault(&result, Pile_UT_Error, 2U, 5U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else
    {
    }

    if (InH2PressProtSW)
    {
        if (input->inH2PressureValue >= SYS_PROT_IN_H2_PRESSURE_HIGH_SHUTDOWN_KPA)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 13U)
            {
                inH2PressureTH |= 0x80U;
            }
        }
        else if (input->inH2PressureValue >= SYS_PROT_IN_H2_PRESSURE_HIGH_WARN_KPA)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 13U)
            {
                inH2PressureTH |= 0x40U;
            }
        }
        else if (input->inH2PressureValue <= SYS_PROT_IN_H2_PRESSURE_LOW_SHUTDOWN_KPA)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 2U)
            {
                inH2PressureTH |= 0x20U;
            }
        }
        else if (input->inH2PressureValue <= SYS_PROT_IN_H2_PRESSURE_LOW_WARN_KPA)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 2U)
            {
                inH2PressureTH |= 0x10U;
            }
        }
        else
        {
            inH2PressureTH = 0U;
        }

        if (inH2PressureTH >= 0x82U)
        {
            ProtectionEval_SetMirrorFault(&result, InH2_OP_Error, 2U, 6U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
        }
        else if (inH2PressureTH >= 0x42U)
        {
            ProtectionEval_SetMirrorFault(&result, InH2_OP_Warning, 1U, 6U, PROTECTION_ACTION_WARNING);
        }
        else if (inH2PressureTH >= 0x22U)
        {
            ProtectionEval_SetMirrorFault(&result, InH2_UP_Error, 2U, 7U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
        }
        else if (inH2PressureTH >= 0x12U)
        {
            ProtectionEval_SetMirrorFault(&result, InH2_UP_Warning, 1U, 7U, PROTECTION_ACTION_WARNING);
        }
        else
        {
        }
    }
    else
    {
        inH2PressureTH = 0U;
    }

    return result;
}

/* 按当前采样量独立计算新保护层结果。 */
static ProtectionEvalResult ProtectionEval_EvaluateNow(void)
{
    ProtectionEvalInput input = {0U};

    input.internalDcdcFault = ProtGetDcdcFault();
    input.dcdcVoltageIn = DCDC_Voltage_IN;
    input.dcdcCurrentIn = DCDC_Current_IN;
    input.pileTemperature = Pile_Temperature;
    input.inH2PressureValue = inH2Pressure;

    return ProtectionEval_EvaluateInput(&input);
}

/* 将旧保护码映射成诊断保护来源，用于保持 UI 最近保护来源字段一致。 */
static DiagnosticProtectId ProtGetDiagId(uint16_t faultCode)
{
    DiagnosticProtectId diagId = kDiagnosticProtectNone;

    switch (faultCode)
    {
    case Pile_OV_Warning:
    case Pile_OV_Error:
        diagId = kDiagnosticProtectPileOverVoltage;
        break;

    case Pile_UV_Warning:
    case Pile_UV_Error:
        diagId = kDiagnosticProtectPileUnderVoltage;
        break;

    case Pile_OC_Warning:
    case Pile_OC_Error:
        diagId = kDiagnosticProtectPileOverCurrent;
        break;

    case Pile_OT_Warning:
    case Pile_OT_Error:
        diagId = kDiagnosticProtectPileOverTemp;
        break;

    case Pile_UT_Error:
        diagId = kDiagnosticProtectPileUnderTemp;
        break;

    case InH2_OP_Warning:
    case InH2_OP_Error:
        diagId = kDiagnosticProtectInH2OverPressure;
        break;

    case InH2_UP_Warning:
    case InH2_UP_Error:
        diagId = kDiagnosticProtectInH2UnderPressure;
        break;

    default:
        diagId = kDiagnosticProtectNone;
        break;
    }

    return diagId;
}

/* 发布保护结果到 UI/调试字段，保证状态机只从一个保护入口拿结果。 */
static void ProtPublishResult(const ProtectionEvalResult *result)
{
    if (result == NULL)
    {
        return;
    }

    /* 这些字段只用于 UI/SWO/Keil Watch，不直接控制硬件。 */
    gProtectionEvalResult.faultCode = result->faultCode;
    gProtectionEvalResult.dcdcFaultCode = result->dcdcFaultCode;
    gProtectionEvalResult.faultBitsLow = result->faultBitsLow;
    gProtectionEvalResult.faultBitsHigh = result->faultBitsHigh;
    gProtectionEvalResult.severity = result->severity;
    gProtectionEvalResult.source = result->source;
    gProtectionEvalResult.action = result->action;
    gProtFaultBitsLow = result->faultBitsLow;
}

/* 按旧电堆保护的动作语义执行保护结果。 */
static void ProtApplyFault(const ProtectionEvalResult *result)
{
    uint16_t faultCode;
    DiagnosticProtectId diagId;
    DiagnosticSeverity severity;
    uint8_t oldBugNumber;

    if ((result == NULL) || (result->faultCode == 0U))
    {
        return;
    }

    faultCode = result->faultCode;
    oldBugNumber = System_ParaStructure.BugNumber;
    diagId = ProtGetDiagId(faultCode);
    severity = (result->severity >= 2U) ? kDiagnosticSeverityError : kDiagnosticSeverityWarning;

    /* 主故障码仍写旧 BugNumber，保证当前 UI 和旧保护链能随时回退。 */
    System_ParaStructure.BugNumber = (uint8_t)faultCode;
    ProtBitsMarkCode((System_ExternalError_t)faultCode);

    if (result->action >= PROTECTION_ACTION_SHUTDOWN_SYSTEM)
    {
        /* 保护类动作保持旧语义：进入关机流程，由状态机统一完成停机吹扫。 */
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        sys_error = 1U;
        ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;

        if (faultCode == Pile_OV_Error)
        {
            /* 旧过压保护会清开机命令，避免保护关机过程中再次启动。 */
            System_Start = SYS_START_CMD_NONE;
        }
        else if (faultCode == Pile_UV_Error)
        {
            /* 旧电堆欠压会同步氢系统欠压码，先保留 UI 兼容字段。 */
            BAT_realtimeInfo.systemState = 1U;
            BAT_realtimeInfo.FcuErrCode = Hy_UnderVol;
        }
        else if (faultCode == Pile_OT_Error)
        {
            /* 旧电堆过温会同步氢系统过温码，先保留 UI 兼容字段。 */
            BAT_realtimeInfo.systemState = 1U;
            BAT_realtimeInfo.FcuErrCode = Hy_OverTemp;
        }
        else
        {
        }
    }
    else if (result->action == PROTECTION_ACTION_WARNING)
    {
        /* 一级阈值只进入报警态，报警恢复由 ProtAlarmRun() 按旧逻辑清除。 */
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
    }
    else
    {
    }

    if ((diagId != kDiagnosticProtectNone) && (oldBugNumber != System_ParaStructure.BugNumber))
    {
        /* 同一故障持续存在时不重复刷诊断事件，避免 UI 日志被 100ms 保护周期刷爆。 */
        DiagnosticRecordEvent(diagId, severity, System_ParaStructure.BugNumber);
    }
}

/* 同步 DCDC 故障到 UI/诊断/外层状态，不控制 DCDC 本体。 */
static void ProtApplyDcdcFault(const ProtectionEvalResult *result)
{
    static uint16_t lastDcdcFault = 0U; /* 记录上一次已上报的 DCDC 故障，避免 100ms 周期重复刷诊断。 */
    uint16_t dcdcFault;

    if (result == NULL)
    {
        return;
    }

    dcdcFault = result->dcdcFaultCode;
    if (dcdcFault == 0U)
    {
        /* DCDC 故障恢复后允许下一次新故障重新记录诊断事件。 */
        lastDcdcFault = 0U;
        return;
    }

    /*
     * DCDC 内部已经自行停机；这里仅同步系统外层状态，
     * 让 UI/诊断知道系统为什么退出运行，并让关机流程关闭氢气和排气输出。
     */
    BAT_realtimeInfo.DcState = 1U;
    BAT_realtimeInfo.DcErrFlag = dcdcFault;
    ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
    BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
    /* 旧运行态 DCDC 故障路径会清启停命令，避免故障停机过程中残留开机/停机命令。 */
    System_Start = SYS_START_CMD_NONE;

    if (lastDcdcFault != dcdcFault)
    {
        SWO_LOG_PROT_EVENT("dcdc_fault",
                           (uint32_t)dcdcFault,
                           (uint32_t)BAT_realtimeInfo.systemStatus,
                           (uint32_t)DCDC_Voltage_OUT);
        DiagnosticRecordEvent(kDiagnosticProtectDcdcFault, kDiagnosticSeverityError, (uint8_t)dcdcFault);
        lastDcdcFault = dcdcFault;
    }
}

/**
 * @brief 执行当前运行态保护服务。
 * @param 无。
 * @return 当前保护评估结果，供调试或上层记录使用。
 * @note 只应在 SYSTEM_RUNNING / SYSTEM_ALARM 这类已经建立电堆和进氢条件的状态调用；
 *       待机态不调用，避免把未开阀、未建压误报成真实保护故障。
 */
ProtectionEvalResult ProtRun(void)
{
    ProtectionEvalResult result;

    if (BAT_realtimeInfo.systemStatus == SYSTEM_ALARM)
    {
        /* 报警恢复判断也收进保护模块，状态机不再直接调用报警保护细节。 */
        ProtAlarmRun();
    }

#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
    {
        uint16_t dcdcFault = ProtGetDcdcFault();

        /*
         * 电源单测模式只测试 DCDC 输入/输出，不建立电堆和进氢流程。
         * 这里屏蔽电堆/进氢保护，只同步 DCDC 自身故障，避免单测模式被氢气条件误停机。
         */
        result.faultCode = 0U;
        result.dcdcFaultCode = dcdcFault;
        result.faultBitsLow = ProtectionEval_GetFaultBitFromDcdcCode(dcdcFault);
        result.faultBitsHigh = 0U;
        result.severity = (dcdcFault != 0U) ? 2U : 0U;
        result.source = (dcdcFault != 0U) ? (uint8_t)kDiagnosticProtectDcdcFault : 0U;
        result.action = (dcdcFault != 0U) ? PROTECTION_ACTION_SHUTDOWN_SYSTEM : PROTECTION_ACTION_NONE;
    }
#else
    result = ProtectionEval_EvaluateNow();
#endif
    ProtPublishResult(&result);
    ProtApplyDcdcFault(&result);
    ProtApplyFault(&result);

    return result;
}


/**
 * @brief 清除 UI 多故障 bitmask 影子缓存。
 * @param 无。
 * @return 无。
 * @note 只在旧 BugNumber 已经被状态机明确清掉、或新一轮启动开始时调用；不修改旧保护计数、不改变保护动作。
 */
void ProtBitsClear(void)
{
    /* 旧主故障码清零后同步清 UI 多故障 bit，避免 UI 短时间显示上一轮故障。 */
    gProtFaultBitsLow = 0U;
}

/**
 * @brief 按旧保护码置位 UI 多故障 bitmask。
 * @param faultCode 旧外部保护/报警码，取 System_ExternalError_t。
 * @return 无。
 * @note 只同步显示字段，不写 BugNumber，不改变状态机和硬件输出。
 */
void ProtBitsMarkCode(System_ExternalError_t faultCode)
{
    uint16_t faultBitMask = ProtectionEval_GetFaultBitFromExternalCode((uint16_t)faultCode);

    /* 自检等非运行保护路径也要跟随旧故障码置 bit，保证 UI 多故障字段一致。 */
    gProtFaultBitsLow |= faultBitMask;
}

/**
 * @brief 按旧保护码清除 UI 多故障 bitmask。
 * @param faultCode 旧外部保护/报警码，取 System_ExternalError_t。
 * @return 无。
 * @note 主要用于旧报警恢复时同步清 bit；不修改旧保护计数。
 */
void ProtBitsClearCode(System_ExternalError_t faultCode)
{
    uint16_t faultBitMask = ProtectionEval_GetFaultBitFromExternalCode((uint16_t)faultCode);

    /* 只清当前恢复的故障类别，避免误清其它仍存在的多故障 bit。 */
    gProtFaultBitsLow &= (uint16_t)(~faultBitMask);
}

/* 电堆温度传感器自检：检测温度采样是否处于合理范围。 */
ErrorStatus Pile_TempSensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        /* 直接读取 ADC 慢速任务更新的电堆温度缓存，避免再走旧通道兼容接口。 */
        if ((Pile_Temperature > -40) && (Pile_Temperature < 150))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

/* 进氢压力传感器自检：检测原始电压是否处于有效范围。 */
ErrorStatus InH2_PressSensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        /* 传感器自检只判断电压有效性，电压值由 ADC 慢速任务统一缓存。 */
        float temp = inH2PressureVolt;
        if ((temp > PressureVol_L) && (temp < PressureVol_H))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

/* 电堆报警恢复逻辑：采样恢复正常后清除一级报警，不处理二级保护。 */
static void ProtAlarmRun(void)
{
    static uint32_t lastAlarmTick = 0U; /* 上一次报警恢复检查时间，保持旧报警态 1s 节奏。 */
    uint32_t nowTick = HAL_GetTick();

    if ((nowTick - lastAlarmTick) < PROT_ALARM_CLEAR_PERIOD_MS)
    {
        /* 报警恢复不需要高频判断，避免状态在阈值附近快速抖动。 */
        return;
    }
    lastAlarmTick = nowTick;

    if ((DCDC_Voltage_IN < SYS_PROT_STACK_VOLTAGE_HIGH_WARN_V) && (DCDC_Voltage_IN > SYS_PROT_STACK_VOLTAGE_LOW_WARN_V))
    {
        if ((System_ParaStructure.BugNumber == Pile_OV_Warning) || (System_ParaStructure.BugNumber == Pile_UV_Warning))
        {
            ProtBitsClearCode((System_ExternalError_t)System_ParaStructure.BugNumber);
            System_ParaStructure.BugNumber = 0;
        }
    }

    if (DCDC_Current_IN < SYS_PROT_STACK_CURRENT_WARN_A)
    {
        if (System_ParaStructure.BugNumber == Pile_OC_Warning)
        {
            ProtBitsClearCode((System_ExternalError_t)System_ParaStructure.BugNumber);
            System_ParaStructure.BugNumber = 0;
        }
    }

    if (Pile_Temperature < SYS_PROT_STACK_TEMP_WARN_C)
    {
        if (System_ParaStructure.BugNumber == Pile_OT_Warning)
        {
            ProtBitsClearCode((System_ExternalError_t)System_ParaStructure.BugNumber);
            System_ParaStructure.BugNumber = 0;
        }
    }

    if ((inH2Pressure < SYS_PROT_IN_H2_PRESSURE_HIGH_WARN_KPA) && (inH2Pressure > SYS_PROT_IN_H2_PRESSURE_LOW_WARN_KPA))
    {
        if ((System_ParaStructure.BugNumber == InH2_OP_Warning) || (System_ParaStructure.BugNumber == InH2_UP_Warning))
        {
            ProtBitsClearCode((System_ExternalError_t)System_ParaStructure.BugNumber);
            System_ParaStructure.BugNumber = 0;
        }
    }

}
