#include "sys_prot.h"

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "dcConfig.h"
#include "control_diagnostic.h"
#include "System_Data.h"

volatile ProtectionEvalResult gProtectionEvalResult = {0U}; /* 新保护评估层当前结果，供 Keil Watch/UI 调试查看 */
volatile ProtectionTraceItem gProtectionTrace[PROTECTION_TRACE_SIZE] = {0U}; /* 新旧保护链对比环形记录 */
volatile uint8_t gProtectionTraceIndex = 0U; /* gProtectionTrace 当前写入下标 */
volatile uint16_t gProtectionTraceCount = 0U; /* gProtectionTrace 已写入条数 */

/* 判断旧状态机状态是否已经进入保护/关机类状态。 */
static uint8_t ProtectionEval_IsProtectStatus(uint8_t status)
{
    return ((status == SYSTEM_SHUTTING_DOWN) ||
            (status == SYSTEM_PROTECT_SHUTDOWN) ||
            (status == SYSTEM_CRITICAL_SHUTDOWN) ||
            (status == SYSTEM_STARTUP_FAILURE)) ? 1U : 0U;
}

/* 合并一条保护判断结果：动作等级更高的结果覆盖当前主故障。 */
static void ProtectionEval_Apply(ProtectionEvalResult *result,
                                 uint16_t faultCode,
                                 uint16_t dcdcFaultCode,
                                 uint8_t severity,
                                 uint8_t source,
                                 uint8_t action)
{
    if (result == NULL)
    {
        return;
    }

    if (dcdcFaultCode != 0U)
    {
        result->dcdcFaultCode = dcdcFaultCode;
    }

    if (action >= result->action)
    {
        result->faultCode = faultCode;
        result->severity = severity;
        result->source = source;
        result->action = action;
    }
}

/* 按当前采样量独立计算新保护层结果；只评估，不直接控制硬件。 */
static ProtectionEvalResult ProtectionEval_EvaluateNow(void)
{
    ProtectionEvalResult result = {0U}; /* 本次评估输出结果 */
    uint16_t internalDcdcFault = (uint16_t)g_sys_data.error_code; /* DCDC 内部状态机上报的错误码 */

    /* DCDC 内部故障单独记录为 dcdcFaultCode，便于 UI 区分来源。 */
    if (internalDcdcFault != 0U)
    {
        ProtectionEval_Apply(&result, 0U, internalDcdcFault, 2U, 13U, PROTECTION_ACTION_STOP_DCDC);
    }

    /* 电堆/DCDC 输入电压保护判断：二级阈值保护关机，一级阈值报警。 */
    if (DCDC_Voltage_IN >= PileVoltTHMax[1])
    {
        ProtectionEval_Apply(&result, Pile_OV_Error, 0U, 2U, 1U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (DCDC_Voltage_IN >= PileVoltTHMax[0])
    {
        ProtectionEval_Apply(&result, Pile_OV_Warning, 0U, 1U, 1U, PROTECTION_ACTION_WARNING);
    }
    else if (DCDC_Voltage_IN <= PileVoltTHMin[1])
    {
        ProtectionEval_Apply(&result, Pile_UV_Error, 0U, 2U, 2U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (DCDC_Voltage_IN <= PileVoltTHMin[0])
    {
        ProtectionEval_Apply(&result, Pile_UV_Warning, 0U, 1U, 2U, PROTECTION_ACTION_BLOCK_DCDC_START);
    }
    else
    {
    }

    /* 电堆/DCDC 输入电流保护判断。 */
    if (DCDC_Current_IN >= PileCurrTHMax[1])
    {
        ProtectionEval_Apply(&result, Pile_OC_Error, 0U, 2U, 3U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (DCDC_Current_IN >= PileCurrTHMax[0])
    {
        ProtectionEval_Apply(&result, Pile_OC_Warning, 0U, 1U, 3U, PROTECTION_ACTION_WARNING);
    }
    else
    {
    }

    /* 电堆温度保护判断。 */
    if (Pile_Temperature >= PileTempTHMax[1])
    {
        ProtectionEval_Apply(&result, Pile_OT_Error, 0U, 2U, 4U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (Pile_Temperature >= PileTempTHMax[0])
    {
        ProtectionEval_Apply(&result, Pile_OT_Warning, 0U, 1U, 4U, PROTECTION_ACTION_WARNING);
    }
    else if (Pile_Temperature <= PileTempTHMin)
    {
        ProtectionEval_Apply(&result, Pile_UT_Error, 0U, 2U, 5U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else
    {
    }

    /* 进氢压力保护判断。 */
    if (inH2Pressure >= InH2PressureTHMax[1])
    {
        ProtectionEval_Apply(&result, InH2_OP_Error, 0U, 2U, 6U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (inH2Pressure >= InH2PressureTHMax[0])
    {
        ProtectionEval_Apply(&result, InH2_OP_Warning, 0U, 1U, 6U, PROTECTION_ACTION_WARNING);
    }
    else if (inH2Pressure <= InH2PressureTHMin[1])
    {
        ProtectionEval_Apply(&result, InH2_UP_Error, 0U, 2U, 7U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (inH2Pressure <= InH2PressureTHMin[0])
    {
        ProtectionEval_Apply(&result, InH2_UP_Warning, 0U, 1U, 7U, PROTECTION_ACTION_WARNING);
    }
    else
    {
    }

    /* 氢瓶压力欠压保护判断。 */
    if (H2Pressure <= H2PressureTHMin[1])
    {
        ProtectionEval_Apply(&result, H2_UP_Error, 0U, 2U, 8U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (H2Pressure <= H2PressureTHMin[0])
    {
        ProtectionEval_Apply(&result, H2_UP_Warning, 0U, 1U, 8U, PROTECTION_ACTION_WARNING);
    }
    else
    {
    }

    /* DCDC 温度保护判断。 */
    if (DC_Temperature >= DcTempTHMax[1])
    {
        ProtectionEval_Apply(&result, DC_OT_Error, 0U, 2U, 10U, PROTECTION_ACTION_SHUTDOWN_SYSTEM);
    }
    else if (DC_Temperature >= DcTempTHMax[0])
    {
        ProtectionEval_Apply(&result, DC_OT_Warning, 0U, 1U, 10U, PROTECTION_ACTION_WARNING);
    }
    else
    {
    }

    return result;
}

/* 更新新保护结果，并把新旧保护链差异写入环形 trace。 */
void ProtectionEval_UpdateTrace(void)
{
    ProtectionEvalResult newResult = ProtectionEval_EvaluateNow(); /* 新保护层本周期评估结果 */
    uint16_t oldFaultCode = System_ParaStructure.BugNumber; /* 旧保护链当前故障码 */
    uint16_t oldDcdcFault = (uint16_t)DCDC_Fault_num; /* 旧保护链 DCDC 故障码 */
    uint8_t oldSystemStatus = (uint8_t)BAT_realtimeInfo.systemStatus; /* 旧状态机当前状态 */
    uint16_t mismatchReason = PROTECTION_MISMATCH_NONE; /* 新旧保护链差异原因 */
    uint8_t index = gProtectionTraceIndex; /* 本次写入的环形缓冲下标 */
    uint8_t oldProtect = ProtectionEval_IsProtectStatus(oldSystemStatus); /* 旧状态机是否处于保护状态 */

    /* 先比较主故障码，再比较 DCDC 故障码，最后比较保护动作方向。 */
    if (oldFaultCode != newResult.faultCode)
    {
        mismatchReason = PROTECTION_MISMATCH_FAULT_CODE;
    }
    else if (oldDcdcFault != newResult.dcdcFaultCode)
    {
        mismatchReason = PROTECTION_MISMATCH_DCDC_FAULT;
    }
    else if ((oldProtect != 0U) && (newResult.action < PROTECTION_ACTION_SHUTDOWN_SYSTEM))
    {
        mismatchReason = PROTECTION_MISMATCH_OLD_PROTECT_NEW_NONE;
    }
    else if ((oldProtect == 0U) && (newResult.action >= PROTECTION_ACTION_SHUTDOWN_SYSTEM))
    {
        mismatchReason = PROTECTION_MISMATCH_NEW_PROTECT_OLD_NONE;
    }
    else
    {
    }

    gProtectionEvalResult.faultCode = newResult.faultCode;
    gProtectionEvalResult.dcdcFaultCode = newResult.dcdcFaultCode;
    gProtectionEvalResult.severity = newResult.severity;
    gProtectionEvalResult.source = newResult.source;
    gProtectionEvalResult.action = newResult.action;

    /* 把本周期对比结果写入环形数组，现场没有日志时可直接用 Debug 查看。 */
    gProtectionTrace[index].tick = HAL_GetTick();
    gProtectionTrace[index].oldFaultCode = oldFaultCode;
    gProtectionTrace[index].newFaultCode = newResult.faultCode;
    gProtectionTrace[index].oldDcdcFault = oldDcdcFault;
    gProtectionTrace[index].newDcdcFault = newResult.dcdcFaultCode;
    gProtectionTrace[index].oldSystemStatus = oldSystemStatus;
    gProtectionTrace[index].newAction = newResult.action;
    gProtectionTrace[index].mismatchReason = mismatchReason;

    index++;
    if (index >= PROTECTION_TRACE_SIZE)
    {
        index = 0U;
    }
    gProtectionTraceIndex = index;

    if (gProtectionTraceCount < PROTECTION_TRACE_SIZE)
    {
        gProtectionTraceCount++;
    }
}

/* 旧电堆保护逻辑：根据电压、电流、温度、压力等阈值触发报警或关机。 */
void Pile_Protect(void)
{
    static uint8_t PileVoltTH = 0, PileCurrTH = 0, PileTempTH = 0, InH2PressureTH = 0, H2PressureTH = 0, /* 各保护项连续触发计数和等级标志 */
                   H2ContentTH = 0;

    /* 电堆/DCDC 输入电压保护判断：二级阈值保护关机，一级阈值报警。 */
    if (DCDC_Voltage_IN >= PileVoltTHMax[1])
    {
        PileVoltTH &= 0x0F;
        PileVoltTH++;
        if (PileVoltTH >= 2)
        {
            PileVoltTH |= 0x80;
        }
    }
    else if (DCDC_Voltage_IN >= PileVoltTHMax[0])
    {
        PileVoltTH &= 0x0F;
        PileVoltTH++;
        if (PileVoltTH >= 2)
        {
            PileVoltTH |= 0x40;
        }
    }
    else if (DCDC_Voltage_IN <= PileVoltTHMin[1])
    {
        PileVoltTH &= 0x0F;
        PileVoltTH++;
        if (PileVoltTH >= 2)
        {
            PileVoltTH |= 0x20;
        }
    }
    else if (DCDC_Voltage_IN <= PileVoltTHMin[0])
    {
        PileVoltTH &= 0x0F;
        PileVoltTH++;
        if (PileVoltTH >= 2)
        {
            PileVoltTH |= 0x10;
        }
    }
    else
    {
        PileVoltTH = 0;
    }
    /* 0x80/0x40/0x20/0x10 表示保护等级位，低 4 位表示连续触发次数。 */
    if (PileVoltTH >= 0x82)
    {
        PileVoltTH = 0;
        System_Start = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_ParaStructure.BugNumber = Pile_OV_Error;
        DiagnosticRecordEvent(kDiagnosticProtectPileOverVoltage, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        sys_error = 1;
        return;
    }
    else if (PileVoltTH >= 0x42)
    {
        PileVoltTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
        System_ParaStructure.BugNumber = Pile_OV_Warning;
        DiagnosticRecordEvent(kDiagnosticProtectPileOverVoltage, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
    }
    else if (PileVoltTH >= 0x22)
    {
        PileVoltTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        BAT_realtimeInfo.systemState = 1;
        BAT_realtimeInfo.FcuErrCode = Hy_UnderVol;
        System_ParaStructure.BugNumber = Pile_UV_Error;
        DiagnosticRecordEvent(kDiagnosticProtectPileUnderVoltage, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        sys_error = 1;
        return;
    }
    else if (PileVoltTH >= 0x12)
    {
        PileVoltTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
        System_ParaStructure.BugNumber = Pile_UV_Warning;
        DiagnosticRecordEvent(kDiagnosticProtectPileUnderVoltage, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
    }

    /* 电堆/DCDC 输入电流保护判断。 */
    if (DCDC_Current_IN >= PileCurrTHMax[1])
    {
        PileCurrTH &= 0x0F;
        PileCurrTH++;
        if (PileCurrTH >= 2)
        {
            PileCurrTH |= 0x80;
        }
    }
    else if (DCDC_Current_IN >= PileCurrTHMax[0])
    {
        PileCurrTH &= 0x0F;
        PileCurrTH++;
        if (PileCurrTH >= 2)
        {
            PileCurrTH |= 0x40;
        }
    }
    else
    {
        PileCurrTH = 0;
    }
    if (PileCurrTH >= 0x82)
    {
        PileCurrTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_ParaStructure.BugNumber = Pile_OC_Error;
        DiagnosticRecordEvent(kDiagnosticProtectPileOverCurrent, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        sys_error = 1;
        return;
    }
    else if (PileCurrTH >= 0x42)
    {
        PileCurrTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
        System_ParaStructure.BugNumber = Pile_OC_Warning;
        DiagnosticRecordEvent(kDiagnosticProtectPileOverCurrent, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
    }

    /* 电堆温度保护判断。 */
    if (Pile_Temperature >= PileTempTHMax[1])
    {
        PileTempTH &= 0x0F;
        PileTempTH++;
        if (PileTempTH >= 11)
        {
            PileTempTH |= 0x80;
        }
    }
    else if (Pile_Temperature >= PileTempTHMax[0])
    {
        PileTempTH &= 0x0F;
        PileTempTH++;
        if (PileTempTH >= 11)
        {
            PileTempTH |= 0x40;
        }
    }
    else if (Pile_Temperature <= PileTempTHMin)
    {
        PileTempTH &= 0x0F;
        PileTempTH++;
        if (PileTempTH >= 11)
        {
            PileTempTH |= 0x20;
        }
    }
    else
    {
        PileTempTH = 0;
    }
    if (PileTempTH >= 0x82)
    {
        PileTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        BAT_realtimeInfo.systemState = 1;
        BAT_realtimeInfo.FcuErrCode = Hy_OverTemp;
        System_ParaStructure.BugNumber = Pile_OT_Error;
        DiagnosticRecordEvent(kDiagnosticProtectPileOverTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        sys_error = 1;
        return;
    }
    else if (PileTempTH >= 0x42)
    {
        PileTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
        System_ParaStructure.BugNumber = Pile_OT_Warning;
        DiagnosticRecordEvent(kDiagnosticProtectPileOverTemp, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
    }
    else if (PileTempTH >= 0x22)
    {
        PileTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_ParaStructure.BugNumber = Pile_UT_Error;
        DiagnosticRecordEvent(kDiagnosticProtectPileUnderTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        sys_error = 1;
        return;
    }

    if (InH2PressProtSW)
    {
        /* 进氢压力保护判断。 */
    if (inH2Pressure >= InH2PressureTHMax[1])
        {
            InH2PressureTH &= 0x0F;
            InH2PressureTH++;
            if (InH2PressureTH >= 13)
            {
                InH2PressureTH |= 0x80;
            }
        }
        else if (inH2Pressure >= InH2PressureTHMax[0])
        {
            InH2PressureTH &= 0x0F;
            InH2PressureTH++;
            if (InH2PressureTH >= 13)
            {
                InH2PressureTH |= 0x40;
            }
        }
        else if (inH2Pressure <= InH2PressureTHMin[1])
        {
            InH2PressureTH &= 0x0F;
            InH2PressureTH++;
            if (InH2PressureTH >= 2)
            {
                InH2PressureTH |= 0x20;
            }
        }
        else if (inH2Pressure <= InH2PressureTHMin[0])
        {
            InH2PressureTH &= 0x0F;
            InH2PressureTH++;
            if (InH2PressureTH >= 2)
            {
                InH2PressureTH |= 0x10;
            }
        }
        else
        {
            InH2PressureTH = 0;
        }
        if (InH2PressureTH >= 0x82)
        {
            InH2PressureTH = 0;
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            System_ParaStructure.BugNumber = InH2_OP_Error;
            DiagnosticRecordEvent(kDiagnosticProtectInH2OverPressure, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
            sys_error = 1;
            return;
        }
        else if (InH2PressureTH >= 0x42)
        {
            InH2PressureTH = 0;
            BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
            System_ParaStructure.BugNumber = InH2_OP_Warning;
            DiagnosticRecordEvent(kDiagnosticProtectInH2OverPressure, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
        }
        else if (InH2PressureTH >= 0x22)
        {
            InH2PressureTH = 0;
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            System_ParaStructure.BugNumber = InH2_UP_Error;
            DiagnosticRecordEvent(kDiagnosticProtectInH2UnderPressure, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
            sys_error = 1;
            return;
        }
        else if (InH2PressureTH >= 0x12)
        {
            InH2PressureTH = 0;
            BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
            System_ParaStructure.BugNumber = InH2_UP_Warning;
            DiagnosticRecordEvent(kDiagnosticProtectInH2UnderPressure, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
        }
    }

    if (H2BotPrseeProtSW)
    {
        /* 氢瓶压力欠压保护判断。 */
    if (H2Pressure <= H2PressureTHMin[1])
        {
            H2PressureTH &= 0x0F;
            H2PressureTH++;
            if (H2PressureTH >= 2)
            {
                H2PressureTH |= 0x80;
            }
        }
        else if (H2Pressure <= H2PressureTHMin[0])
        {
            H2PressureTH &= 0x0F;
            H2PressureTH++;
            if (H2PressureTH >= 2)
            {
                H2PressureTH |= 0x40;
            }
        }
        else
        {
            H2PressureTH = 0;
        }
        if (H2PressureTH >= 0x82)
        {
            H2PressureTH = 0;
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            BAT_realtimeInfo.systemState = 1;
            BAT_realtimeInfo.FcuErrCode = HyCylinderReplace;
            System_ParaStructure.BugNumber = H2_UP_Error;
            DiagnosticRecordEvent(kDiagnosticProtectBottleH2UnderPressure, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
            sys_error = 1;
            return;
        }
        else if (H2PressureTH >= 0x42)
        {
            H2PressureTH = 0;
            BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
            System_ParaStructure.BugNumber = H2_UP_Warning;
            DiagnosticRecordEvent(kDiagnosticProtectBottleH2UnderPressure, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
        }
    }

    H2ConceProtSW = 0;
    if (H2ConceProtSW)
    {
        if (System_ParaStructure.HydrogenContent >= H2ContentTHMax[1])
        {
            H2ContentTH &= 0x0F;
            H2ContentTH++;
            if (H2ContentTH >= 2)
            {
                H2ContentTH |= 0x80;
            }
        }
        else if (System_ParaStructure.HydrogenContent >= H2ContentTHMax[0])
        {
            H2ContentTH &= 0x0F;
            H2ContentTH++;
            if (H2ContentTH >= 2)
            {
                H2ContentTH |= 0x40;
            }
        }
        else
        {
            H2ContentTH = 0;
        }
        if (H2ContentTH >= 0x82)
        {
            H2ContentTH = 0;
            BAT_realtimeInfo.systemState = SYSTEM_SHUTTING_DOWN;
            BAT_realtimeInfo.FcuErrCode = HyCylinderLeak;
            BAT_realtimeInfo.systemState = 1;
            System_ParaStructure.BugNumber = H2_Leak_Error;
            DiagnosticRecordEvent(kDiagnosticProtectH2Leak, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
            sys_error = 1;
            return;
        }
        else if (H2ContentTH >= 0x42)
        {
            H2ContentTH = 0;
            BAT_realtimeInfo.systemState = SYSTEM_ALARM;
            System_ParaStructure.BugNumber = H2_Leak_Warning;
            DiagnosticRecordEvent(kDiagnosticProtectH2Leak, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
        }
    }

    if (BAT_realtimeInfo.Hy_SOC < 10)
    {
        BAT_realtimeInfo.systemState = 1;
        BAT_realtimeInfo.FcuErrCode = HyCylinderReplace;
    }
}

/* 旧 DCDC 保护逻辑：检测 DCDC 温度等条件并触发保护。 */
void DCDC_Protect(void)
{
    static uint8_t DcTempTH = 0;

    /* DCDC 温度保护判断。 */
    if (DC_Temperature >= DcTempTHMax[1])
    {
        DcTempTH &= 0x0F;
        DcTempTH++;
        if (DcTempTH >= 11)
        {
            DcTempTH |= 0x80;
        }
    }
    else if (DC_Temperature >= DcTempTHMax[0])
    {
        DcTempTH &= 0x0F;
        DcTempTH++;
        if (DcTempTH >= 11)
        {
            DcTempTH |= 0x40;
        }
    }
    else
    {
        DcTempTH = 0;
    }
    if (DcTempTH >= 0x82)
    {
        DcTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_ParaStructure.BugNumber = DC_OT_Error;
        DiagnosticRecordEvent(kDiagnosticProtectDcdcOverTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        sys_error = 1;
        return;
    }
    else if (DcTempTH >= 0x42)
    {
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
        System_ParaStructure.BugNumber = DC_OT_Warning;
        DiagnosticRecordEvent(kDiagnosticProtectDcdcOverTemp, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
    }
}

/* 电池保护入口：当前为空实现，保留接口兼容。 */
void Battery_Protect(void)
{
}

/* 环境温度保护入口：当前为空实现，保留接口兼容。 */
void EVN_Temp_Protect(void)
{
    static uint8_t EvnTempTH = 0;

    if (System_ParaStructure.ENVtemperature >= EvnTempTHMax[1])
    {
        EvnTempTH &= 0x0F;
        EvnTempTH |= 0x80;
        EvnTempTH++;
    }
    else if (System_ParaStructure.ENVtemperature >= EvnTempTHMax[0])
    {
        EvnTempTH &= 0x0F;
        EvnTempTH |= 0x40;
        EvnTempTH++;
    }
    else if (System_ParaStructure.ENVtemperature <= EvnTempTHMin)
    {
        EvnTempTH &= 0x0F;
        EvnTempTH |= 0x20;
        EvnTempTH++;
    }
    else
    {
        EvnTempTH = 0;
    }
    if (EvnTempTH >= 0x82)
    {
        EvnTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_ParaStructure.BugNumber = Evn_OT_Error;
        DiagnosticRecordEvent(kDiagnosticProtectEnvOverTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        return;
    }
    else if (EvnTempTH >= 0x42)
    {
        EvnTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_ALARM;
        System_ParaStructure.BugNumber = Evn_OT_Warning;
        DiagnosticRecordEvent(kDiagnosticProtectEnvOverTemp, kDiagnosticSeverityWarning, System_ParaStructure.BugNumber);
    }
    else if (EvnTempTH >= 0x22)
    {
        EvnTempTH = 0;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        System_ParaStructure.BugNumber = Evn_UT_Error;
        DiagnosticRecordEvent(kDiagnosticProtectEnvUnderTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
        return;
    }
}

/* 风扇传感器自检：当前直接返回成功，保留接口。 */
ErrorStatus Fan_Sensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 20;
    PWM_SETState(PWM_FAN_ctrl1, 25000, FanMinSpeed1, 1);
    HAL_Delay(100);
    while (timeout--)
    {
        FanSpeed = Get_FAN_FG(FAN_FGcount1);
        if (FanSpeed > 0)
            success_accum++;
        HAL_Delay(100);
    }
    PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

/* DC 温度传感器自检：检测温度采样是否处于合理范围。 */
ErrorStatus DC_TempSensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        // DC_Temperature = ;
        if ((DC_Temperature > -40) && (DC_Temperature < 150))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

/* 电堆温度传感器自检：检测温度采样是否处于合理范围。 */
ErrorStatus Pile_TempSensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        Pile_Temperature = (int16_t)Get_SC_Temp(SC_FCtemp);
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
        float temp = Get_SC_Voltage(SC_Press_H2);
        if ((temp > PressureVol_L) && (temp < PressureVol_H))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

/* 氢瓶压力传感器自检：检测原始电压是否处于有效范围。 */
ErrorStatus H2_PressSensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        float temp = Get_SC_Voltage(SC_Press_H2bottle);
        if ((temp > PressureVol_L) && (temp < PressureVol_H))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

// ErrorStatus H2_ContentSensor_Check(void)
//{

// }

/* 环境温度传感器自检：检测温度采样是否处于合理范围。 */
ErrorStatus Evn_TempSensor_Check(void)
{

    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        System_ParaStructure.ENVtemperature = (int16_t)Get_SC_Temp(SC_AMtemp);
        if ((System_ParaStructure.ENVtemperature > -40) && (System_ParaStructure.ENVtemperature < 150))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

/* 电堆报警逻辑：达到一级阈值时只记录报警，不立即关机。 */
void Pile_Alarm(void)
{

    if ((DCDC_Voltage_IN < PileVoltTHMax[0]) && (DCDC_Voltage_IN > PileVoltTHMin[0]))
    {
        if ((System_ParaStructure.BugNumber == Pile_OV_Warning) || (System_ParaStructure.BugNumber == Pile_UV_Warning))
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    if (DCDC_Current_IN < PileCurrTHMax[0])
    {
        if (System_ParaStructure.BugNumber == Pile_OC_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    if (Pile_Temperature < PileTempTHMax[0])
    {
        if (System_ParaStructure.BugNumber == Pile_OT_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    if ((inH2Pressure < InH2PressureTHMax[0]) && (inH2Pressure > InH2PressureTHMin[0]))
    {
        if ((System_ParaStructure.BugNumber == InH2_OP_Warning) || (System_ParaStructure.BugNumber == InH2_UP_Warning))
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    if (H2Pressure < H2PressureTHMin[0])
    {
        if (System_ParaStructure.BugNumber == H2_UP_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    if (System_ParaStructure.HydrogenContent < H2ContentTHMax[0])
    {
        if (System_ParaStructure.BugNumber == H2_Leak_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }
}

/* DCDC 报警逻辑：达到一级阈值时记录报警。 */
void DCDC_Alarm(void)
{

    if (DC_Temperature < DcTempTHMax[0])
    {
        if (System_ParaStructure.BugNumber == DC_OT_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }
}

/* 环境温度报警逻辑：达到一级阈值时记录报警。 */
void EVN_Temp_Alarm(void)
{

    if (System_ParaStructure.ENVtemperature < EvnTempTHMax[0])
    {
        if (System_ParaStructure.BugNumber == Evn_OT_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }
}
