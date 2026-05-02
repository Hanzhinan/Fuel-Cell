#ifndef CONTROL_DIAGNOSTIC_H
#define CONTROL_DIAGNOSTIC_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 诊断事件等级，用于区分告警与保护停机。 */
typedef enum
{
    kDiagnosticSeverityNone = 0U,    /* 无诊断事件 */
    kDiagnosticSeverityWarning = 1U, /* 告警事件，系统可继续运行或进入告警态 */
    kDiagnosticSeverityError = 2U    /* 保护事件，系统需要执行停机保护 */
} DiagnosticSeverity;

/* 诊断来源编号，用于标识最后一次由谁触发了事件。 */
typedef enum
{
    kDiagnosticProtectNone = 0U,                  /* 无保护来源 */
    kDiagnosticProtectPileOverVoltage = 1U,       /* 电堆输入过压 */
    kDiagnosticProtectPileUnderVoltage = 2U,      /* 电堆输入欠压 */
    kDiagnosticProtectPileOverCurrent = 3U,       /* 电堆输入过流 */
    kDiagnosticProtectPileOverTemp = 4U,          /* 电堆过温 */
    kDiagnosticProtectPileUnderTemp = 5U,         /* 电堆低温 */
    kDiagnosticProtectInH2OverPressure = 6U,      /* 进氢压力过高 */
    kDiagnosticProtectInH2UnderPressure = 7U,     /* 进氢压力过低 */
    kDiagnosticProtectBottleH2UnderPressure = 8U, /* 氢瓶压力过低 */
    kDiagnosticProtectH2Leak = 9U,                /* 氢气泄漏 */
    kDiagnosticProtectDcdcOverTemp = 10U,         /* DCDC 过温 */
    kDiagnosticProtectEnvOverTemp = 11U,          /* 环境过温 */
    kDiagnosticProtectEnvUnderTemp = 12U,         /* 环境低温 */
    kDiagnosticProtectDcdcFault = 13U,            /* DCDC 模块自身故障 */
    kDiagnosticProtectSelfTestPileTemp = 20U,     /* 自检阶段电堆温度传感器异常 */
    kDiagnosticProtectSelfTestInH2Press = 21U,    /* 自检阶段进氢压力传感器异常 */
    kDiagnosticProtectSelfTestBottleH2Press = 22U,/* 自检阶段氢瓶压力传感器异常 */
    kDiagnosticProtectSelfTestEnvTemp = 23U       /* 自检阶段环境温度传感器异常 */
} DiagnosticProtectId;

/* 最近一次告警或保护触发时的现场快照。 */
typedef struct
{
    uint32_t tickMs;              /* 最近一次事件触发时的系统毫秒计数 */
    uint8_t currentStatus;        /* 当前系统状态，来源于 BAT_realtimeInfo.systemStatus */
    uint8_t lastStatus;           /* 上一次系统状态，用于追踪状态跳转 */
    uint8_t activeBugNumber;      /* 当前正在生效的错误码 */
    uint8_t lastBugNumber;        /* 最近一次事件记录的错误码 */
    uint8_t dcdcFaultCode;        /* 最近一次采集到的 DCDC 故障码 */
    uint8_t severity;             /* 最近一次事件等级，见 DiagnosticSeverity */
    uint16_t protectId;           /* 最近一次事件来源，见 DiagnosticProtectId */
    uint16_t triggerCount;        /* 上电后事件累计触发次数 */
    uint16_t pileVoltage10x;      /* 事件触发时电堆输入电压，单位 0.1V */
    uint16_t pileCurrent10x;      /* 事件触发时电堆输入电流，单位 0.1A */
    uint16_t dcVoltage10x;        /* 事件触发时 DCDC 输出电压，单位 0.1V */
    uint16_t dcCurrent10x;        /* 事件触发时 DCDC 输出电流，单位 0.1A */
    int16_t pileTempC;            /* 事件触发时电堆温度，单位 C */
    int16_t dcTempC;              /* 事件触发时 DCDC 温度，单位 C */
    int16_t envTempC;             /* 事件触发时环境温度，单位 C */
    uint16_t inH2Pressure10x;     /* 事件触发时进氢压力，单位 0.1kPa */
    uint16_t bottleH2Pressure10x; /* 事件触发时氢瓶压力，单位 0.1kPa */
} DiagnosticInfo;

void DiagnosticInit(void); /* 初始化诊断缓存 */
void DiagnosticSyncStatus(void); /* 同步当前状态与上一状态 */
void DiagnosticRecordEvent(DiagnosticProtectId protectId, DiagnosticSeverity severity, uint8_t bugNumber); /* 记录事件快照 */
void DiagnosticGetInfo(DiagnosticInfo *info); /* 获取诊断快照副本 */

#ifdef __cplusplus
}
#endif

#endif /* CONTROL_DIAGNOSTIC_H */
