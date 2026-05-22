/**
 * @file sys_prot.h
 * @brief 系统保护接口声明，保留电堆保护、自检和影子保护对比入口。
 *
 * 调用关系：主状态机周期调用 Pile_Protect() 执行旧电堆/进氢压力保护；
 * 上电自检阶段调用 Pile_TempSensor_Check() 和 InH2_PressSensor_Check()；
 * 调试阶段周期调用 ProtectionEval_UpdateTrace() 生成新旧保护对比快照。
 * DCDC 保护由 DCDC_TEST_Driver 内部错误码上报，本文件不再保留旧 DCDC 空保护入口。
 */
#ifndef __SYS_PROT_H
#define __SYS_PROT_H

#include "stm32f4xx_hal.h"
#include "System_Data.h"

#define sensor_success_num 3        /* 传感器自检连续成功次数阈值 */
#define PROTECTION_TRACE_SIZE 64U   /* 保护对比调试环形缓冲长度 */
#define PROTECTION_COMPARE_LOG_MIN_INTERVAL_MS 1000U /* SWO 对比摘要最小输出间隔 */
#define PROTECTION_SOFTWARE_SELFTEST_ENABLE 0U /* 传感器单测阶段关闭保护软件自测，避免干扰真实传感器日志 */
#define PROTECTION_SELFTEST_LOG_INTERVAL_MS 1000U /* 保护软件自测 SWO 输出间隔 */

void Pile_Protect(void);                 /* 电堆相关保护判断：电压、电流、温度、进氢压力等真实硬件保护 */
ErrorStatus Pile_TempSensor_Check(void); /* 电堆温度传感器自检 */
ErrorStatus InH2_PressSensor_Check(void);/* 进氢压力传感器自检 */

void Pile_Alarm(void);                   /* 电堆相关报警判断 */

/* 新保护评估层建议动作：只用于评估和调试对比，不直接控制硬件。 */
typedef enum
{
    PROTECTION_ACTION_NONE = 0U,             /* 无动作 */
    PROTECTION_ACTION_WARNING = 1U,          /* 仅报警 */
    PROTECTION_ACTION_BLOCK_DCDC_START = 2U, /* 阻止 DCDC 启动 */
    PROTECTION_ACTION_STOP_DCDC = 3U,        /* 停止 DCDC */
    PROTECTION_ACTION_SHUTDOWN_SYSTEM = 4U   /* 系统保护关机 */
} ProtectionAction_t;

/* 新旧保护链对比结果：用于 Keil Watch 判断两套逻辑差异。 */
typedef enum
{
    PROTECTION_MISMATCH_NONE = 0U,              /* 无差异 */
    PROTECTION_MISMATCH_FAULT_CODE = 1U,        /* 故障码不同 */
    PROTECTION_MISMATCH_DCDC_FAULT = 2U,        /* DCDC 故障码不同 */
    PROTECTION_MISMATCH_OLD_PROTECT_NEW_NONE = 3U, /* 旧链保护而新链未保护 */
    PROTECTION_MISMATCH_NEW_PROTECT_OLD_NONE = 4U  /* 新链保护而旧链未保护 */
} ProtectionMismatchReason_t;

/* 新保护评估层当前结果快照。 */
typedef struct
{
    uint16_t faultCode;     /* 新保护链判断出的主故障/报警码 */
    uint16_t dcdcFaultCode; /* DCDC 内部故障码 */
    uint16_t faultBitsLow;  /* 当前所有故障 bit0~bit15，用于 UI 多故障显示 */
    uint16_t faultBitsHigh; /* 当前所有故障 bit16~bit31，预留扩展 */
    uint8_t severity;       /* 严重等级：0=无，1=报警，2=保护 */
    uint8_t source;         /* 保护来源编号 */
    uint8_t action;         /* 建议动作，取 ProtectionAction_t */
} ProtectionEvalResult;

/* 新旧保护链对比记录，用环形数组保存，便于无日志条件下用 Debug 查看。 */
typedef struct
{
    uint32_t tick;          /* 记录时刻 HAL tick */
    uint16_t oldFaultCode;  /* 旧保护链当前故障码 */
    uint16_t newFaultCode;  /* 新保护链当前故障码 */
    uint16_t oldDcdcFault;  /* 旧保护链 DCDC 故障码 */
    uint16_t newDcdcFault;  /* 新保护链 DCDC 故障码 */
    uint8_t oldSystemStatus;/* 旧状态机系统状态 */
    uint8_t oldProtect;     /* 旧状态机是否已经进入保护/关机类状态 */
    uint8_t newAction;      /* 新保护链建议动作 */
    uint8_t compareValid;   /* 1=可对比真实结论，0=当前只适合看对比链路 */
    uint8_t newSource;      /* 新保护链保护来源编号 */
    uint16_t mismatchReason;/* 新旧链差异原因，取 ProtectionMismatchReason_t */
} ProtectionTraceItem;

extern volatile ProtectionEvalResult gProtectionEvalResult;                   /* 新保护评估层当前结果 */
extern volatile ProtectionTraceItem gProtectionTrace[PROTECTION_TRACE_SIZE];   /* 新旧保护对比环形记录 */
extern volatile uint8_t gProtectionTraceIndex;                                 /* 环形记录写入位置 */
extern volatile uint16_t gProtectionTraceCount;                                /* 已记录条数，最大为 PROTECTION_TRACE_SIZE */
extern volatile uint8_t gProtectionCompareValid;                               /* 保护对比是否具备真实硬件意义 */
extern volatile uint16_t gProtectionCompareMismatchReason;                     /* 最新一次新旧保护链差异原因 */
extern volatile uint16_t gProtectionCompareMismatchCount;                      /* 新旧保护链差异累计次数 */

void ProtectionEval_UpdateTrace(void); /* 周期更新新保护评估结果，并写入对比环形记录 */
#endif
