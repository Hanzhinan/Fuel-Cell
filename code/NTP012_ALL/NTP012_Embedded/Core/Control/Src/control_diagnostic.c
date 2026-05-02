#include "control_diagnostic.h"

#include <stddef.h>

#include "stm32f4xx_hal.h"
#include "sys_ctrl.h"

static DiagnosticInfo gDiagnosticInfo; /* 系统诊断快照缓存 */

extern volatile float DCDC_Current_IN;  /* DCDC 输入电流采样值，单位 A */
extern volatile float DCDC_Current_OUT; /* DCDC 输出电流采样值，单位 A */
extern volatile float DCDC_Voltage_IN;  /* DCDC 输入电压采样值，单位 V */
extern volatile float DCDC_Voltage_OUT; /* DCDC 输出电压采样值，单位 V */
extern volatile uint8_t DCDC_Fault_num; /* DCDC 当前故障码，0 表示无故障 */

/* 将浮点测量值转换为 0.1 单位的无符号数，超范围时做钳位。 */
static uint16_t DiagnosticConvertFloat10x(float value)
{
    uint16_t result = 0U;

    if (value <= 0.0f)
    {
        /* 协议字段是无符号数，异常负值统一压到 0，避免回绕。 */
        result = 0U;
    }
    else if (value >= 6553.5f)
    {
        /* 调试载荷只有 16 位，超量程时直接饱和到最大值。 */
        result = 0xFFFFU;
    }
    else
    {
        /* 网页侧统一按 0.1 单位解析，这里直接完成缩放与四舍五入。 */
        result = (uint16_t)((value * 10.0f) + 0.5f);
    }

    return result;
}

/* 抓取当前关键测量值，固定住触发瞬间的现场。 */
static void DiagnosticCaptureSnapshot(DiagnosticInfo *info)
{
    if (info == NULL)
    {
        return;
    }

    /* 保护触发时冻结模拟量，便于网页上位机复盘停机原因。 */
    info->tickMs = HAL_GetTick();
    info->currentStatus = (uint8_t)BAT_realtimeInfo.systemStatus;
    info->activeBugNumber = System_ParaStructure.BugNumber;
    info->dcdcFaultCode = DCDC_Fault_num;
    info->pileVoltage10x = DiagnosticConvertFloat10x(DCDC_Voltage_IN);
    info->pileCurrent10x = DiagnosticConvertFloat10x(DCDC_Current_IN);
    info->dcVoltage10x = DiagnosticConvertFloat10x(DCDC_Voltage_OUT);
    info->dcCurrent10x = DiagnosticConvertFloat10x(DCDC_Current_OUT);
    info->pileTempC = Pile_Temperature;
    info->dcTempC = DC_Temperature;
    info->envTempC = System_ParaStructure.ENVtemperature;
    info->inH2Pressure10x = DiagnosticConvertFloat10x(inH2Pressure);
    info->bottleH2Pressure10x = DiagnosticConvertFloat10x(H2Pressure);
}

/* 初始化诊断缓存，并把当前状态作为初始参考状态。 */
void DiagnosticInit(void)
{
    const DiagnosticInfo emptyInfo = {0U};

    /* 上电时先清空历史事件，再记录当前状态为起始状态。 */
    gDiagnosticInfo = emptyInfo;
    gDiagnosticInfo.currentStatus = (uint8_t)BAT_realtimeInfo.systemStatus;
    gDiagnosticInfo.lastStatus = (uint8_t)BAT_realtimeInfo.systemStatus;
}

/* 同步当前状态与上一次状态，但不覆盖最后一次事件快照。 */
void DiagnosticSyncStatus(void)
{
    uint8_t nowStatus = (uint8_t)BAT_realtimeInfo.systemStatus;

    if (gDiagnosticInfo.currentStatus != nowStatus)
    {
        /* 只有在状态真实跳转时才刷新 lastStatus，避免网页侧看到伪跳变。 */
        gDiagnosticInfo.lastStatus = gDiagnosticInfo.currentStatus;
        gDiagnosticInfo.currentStatus = nowStatus;
    }

    /* 即便没有新事件，也持续刷新当前错误码和 DCDC 故障码。 */
    gDiagnosticInfo.activeBugNumber = System_ParaStructure.BugNumber;
    gDiagnosticInfo.dcdcFaultCode = DCDC_Fault_num;
}

/* 记录一次新的告警或保护事件，并保存触发瞬间的现场量。 */
void DiagnosticRecordEvent(DiagnosticProtectId protectId, DiagnosticSeverity severity, uint8_t bugNumber)
{
    DiagnosticSyncStatus();

    /* 先记录来源和等级，再抓快照，确保网页能同时拿到原因和现场。 */
    gDiagnosticInfo.protectId = (uint16_t)protectId;
    gDiagnosticInfo.severity = (uint8_t)severity;
    gDiagnosticInfo.lastBugNumber = bugNumber;
    gDiagnosticInfo.activeBugNumber = bugNumber;

    /* 触发次数只增不减，达到上限后保持饱和，避免回绕。 */
    if (gDiagnosticInfo.triggerCount < 0xFFFFU)
    {
        gDiagnosticInfo.triggerCount++;
    }

    DiagnosticCaptureSnapshot(&gDiagnosticInfo);
}

/* 读取诊断快照副本，供网页协议层直接打包。 */
void DiagnosticGetInfo(DiagnosticInfo *info)
{
    if (info == NULL)
    {
        return;
    }

    /* 读取前先补一次状态同步，保证“当前状态/当前错误码”是最新值。 */
    DiagnosticSyncStatus();
    *info = gDiagnosticInfo;
}
