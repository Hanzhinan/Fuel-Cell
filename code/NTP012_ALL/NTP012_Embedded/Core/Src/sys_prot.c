#include "sys_prot.h"

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "dcConfig.h"
#include "control_diagnostic.h"

void Pile_Protect(void)
{
    static uint8_t PileVoltTH = 0, PileCurrTH = 0, PileTempTH = 0, InH2PressureTH = 0, H2PressureTH = 0,
                   H2ContentTH = 0;
    // ��ѵ�ѹ��ֵ
    if (DCDC_Voltage_IN >= PileVoltTHMax[1]) // ����
    {
        PileVoltTH &= 0x0F;
        PileVoltTH++;
        if (PileVoltTH >= 2)
        {
            PileVoltTH |= 0x80;
        }
    }
    else if (DCDC_Voltage_IN >= PileVoltTHMax[0]) // ����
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

    // ��ѵ�����ֵ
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

    // ����¶���ֵ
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

    // ����ѹ����ֵ
    if (InH2PressProtSW)
    {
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

    // ��ƿѹ����ֵ
    if (H2BotPrseeProtSW)
    {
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

    // ����й©��ֵ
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

void DCDC_Protect(void)
{
    static uint8_t DcTempTH = 0;
    // dc�¶���ֵ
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

void Battery_Protect(void)
{
}

void EVN_Temp_Protect(void)
{
    static uint8_t EvnTempTH = 0;
    // �����¶���ֵ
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

ErrorStatus Fan_Sensor_Check(void)
{
    // ���ȹ���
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

ErrorStatus DC_TempSensor_Check(void)
{
    // DC�¶ȴ���������
    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        // DC_Temperature = ;
        if ((DC_Temperature > -40) || (DC_Temperature < 150))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

ErrorStatus Pile_TempSensor_Check(void)
{
    // ����¶ȴ���������
    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        Pile_Temperature = (int16_t)Get_SC_Temp(SC_FCtemp);
        if ((Pile_Temperature > -40) || (Pile_Temperature < 150))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

ErrorStatus InH2_PressSensor_Check(void)
{
    // ����ѹ������������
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

ErrorStatus H2_PressSensor_Check(void)
{
    // ��ƿѹ������������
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
//     // ����Ũ�ȴ���������  SC_Press_H2leak
// }

ErrorStatus Evn_TempSensor_Check(void)
{
    // �����¶ȴ���������
    ErrorStatus value;
    uint8_t success_accum = 0, timeout = 10;

    while (timeout--)
    {
        System_ParaStructure.ENVtemperature = (int16_t)Get_SC_Temp(SC_AMtemp);
        if ((System_ParaStructure.ENVtemperature > -40) || (System_ParaStructure.ENVtemperature < 150))
            success_accum++;
        HAL_Delay(100);
    }

    value = (success_accum < sensor_success_num ? ERROR : SUCCESS);

    return value;
}

void Pile_Alarm(void)
{
    // ��ѵ�ѹ��ֵ
    if ((DCDC_Voltage_IN < PileVoltTHMax[0]) && (DCDC_Voltage_IN > PileVoltTHMin[0])) // ����
    {
        if ((System_ParaStructure.BugNumber == Pile_OV_Warning) || (System_ParaStructure.BugNumber == Pile_UV_Warning))
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    // ��ѵ�����ֵ
    if (DCDC_Current_IN < PileCurrTHMax[0]) // ����
    {
        if (System_ParaStructure.BugNumber == Pile_OC_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    // ����¶���ֵ
    if (Pile_Temperature < PileTempTHMax[0]) // ����
    {
        if (System_ParaStructure.BugNumber == Pile_OT_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    // ����ѹ����ֵ
    if ((inH2Pressure < InH2PressureTHMax[0]) && (inH2Pressure > InH2PressureTHMin[0])) // ����
    {
        if ((System_ParaStructure.BugNumber == InH2_OP_Warning) || (System_ParaStructure.BugNumber == InH2_UP_Warning))
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    // ��ƿѹ����ֵ
    if (H2Pressure < H2PressureTHMin[0]) // ����
    {
        if (System_ParaStructure.BugNumber == H2_UP_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }

    // ����й©��ֵ
    if (System_ParaStructure.HydrogenContent < H2ContentTHMax[0]) // ����
    {
        if (System_ParaStructure.BugNumber == H2_Leak_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }
}

void DCDC_Alarm(void)
{
    // dc�¶���ֵ
    if (DC_Temperature < DcTempTHMax[0]) // ����
    {
        if (System_ParaStructure.BugNumber == DC_OT_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }
}

void EVN_Temp_Alarm(void)
{
    // �����¶���ֵ
    if (System_ParaStructure.ENVtemperature < EvnTempTHMax[0]) // ����
    {
        if (System_ParaStructure.BugNumber == Evn_OT_Warning)
        {
            System_ParaStructure.BugNumber = 0;
        }
    }
}
