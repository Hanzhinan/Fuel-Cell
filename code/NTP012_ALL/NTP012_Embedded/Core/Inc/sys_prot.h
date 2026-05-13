#ifndef __SYS_PROT_H
#define __SYS_PROT_H

#include "stm32f4xx_hal.h"

#define sensor_success_num 3        /* 传感器自检连续成功次数阈值 */
#define PROTECTION_TRACE_SIZE 64U   /* 保护对比调试环形缓冲长度 */

#define DC_OT_Warning 0x1   // DC过温报警
#define Pile_OC_Warning 0x2 // 电堆过流报警
#define Pile_UV_Warning 0x3 // 电堆欠压报警
#define Pile_OV_Warning 0x4 // 电堆过压报警
#define Pile_OT_Warning 0x5 // 电堆过温报警
#define InH2_OP_Warning 0x6 // 进氢过压报警
#define InH2_UP_Warning 0x7 // 进氢欠压报警
#define H2_UP_Warning 0x8   // 氢瓶欠压报警
#define H2_Leak_Warning 0x9 // 氢气泄漏报警
#define Evn_OT_Warning 0xA  // 环境温度过温报警
#define Load_OV_Warning 0xB // 电池/负载过压报警
#define Load_UV_Warning 0xC // 电池/负载欠压报警
#define Load_OC_Warning 0xD // 电池/负载过流报警

#define DC_OT_Error 0x81                // DC过温保护
#define DC_TempSensor_Error 0x82        // DC温度传感器故障
#define DC_HardOver_Error 0x83          // DC硬件过流故障
#define Pile_OC_Error 0x84              // 电堆过流保护
#define Pile_UV_Error 0x85              // 电堆欠压保护
#define Pile_OV_Error 0x86              // 电堆过压保护
#define Pile_OT_Error 0x87              // 电堆过温保护
#define Pile_UT_Error 0x88              // 电堆低温保护
#define Pile_TempSensor_Error 0x89      // 电堆温度传感器故障
#define Fan_Error 0x8A                  // 风扇故障
#define InH2_OP_Error 0x8B              // 进氢过压保护
#define InH2_UP_Error 0x8C              // 进氢欠压保护
#define H2_UP_Error 0x8D                // 氢瓶欠压保护
#define H2_Leak_Error 0x8E              // 氢气泄漏保护
#define InH2_PressSensor_Error 0x8F     // 进氢压力传感器故障
#define H2_PressSensor_Error 0x90       // 氢瓶压力传感器故障
#define H2_ContentSensor_Error 0x91     // 氢气浓度传感器故障
#define Evn_OT_Error 0x92               // 环境温度过温保护
#define Evn_UT_Error 0x93               // 环境温度低温保护
#define Evn_TempSensor_Error 0x94       // 环境温度传感器故障
#define Li_over_temp 0x95               // 电池过温
#define Li_short_circuit 0x96           // 短路
#define Li_discharge_over_current 0x97  // 放电过流
#define Li_charge_over_current 0x98     // 充电过流
#define Li_total_voltage_under 0x99     // 总电压欠压
#define Li_total_voltage_over 0x9A      // 总电压过压
#define Li_cell_voltage_under 0x9B      // 单节电池欠压
#define Li_cell_voltage_over 0x9C       // 单节电池过压
#define Li_front_end_collect_error 0x9D // 前端采集错误
#define Li_discharge_low_temp 0x9E      // 放电低温
#define Li_charge_low_temp 0x9F         //  充电低温
#define Li_discharge_over_temp 0xA0     //  放电过温

void Pile_Protect(void);                 /* 电堆相关保护判断：电压、电流、温度、氢压等 */
void DCDC_Protect(void);                 /* DCDC 相关保护判断 */
void Battery_Protect(void);              /* 电池保护入口，当前保留 */
void EVN_Temp_Protect(void);             /* 环境温度保护入口，当前保留 */
ErrorStatus Fan_Sensor_Check(void);      /* 风扇传感器自检 */
ErrorStatus DC_TempSensor_Check(void);   /* DC 温度传感器自检 */
ErrorStatus Pile_TempSensor_Check(void); /* 电堆温度传感器自检 */
ErrorStatus InH2_PressSensor_Check(void);/* 进氢压力传感器自检 */
ErrorStatus H2_PressSensor_Check(void);  /* 氢瓶压力传感器自检 */
ErrorStatus H2_ContentSensor_Check(void);/* 氢气浓度传感器自检 */
ErrorStatus Evn_TempSensor_Check(void);  /* 环境温度传感器自检 */

void Pile_Alarm(void);                   /* 电堆相关报警判断 */
void DCDC_Alarm(void);                   /* DCDC 相关报警判断 */
void EVN_Temp_Alarm(void);               /* 环境温度报警判断 */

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
    uint8_t newAction;      /* 新保护链建议动作 */
    uint16_t mismatchReason;/* 新旧链差异原因，取 ProtectionMismatchReason_t */
} ProtectionTraceItem;

extern volatile ProtectionEvalResult gProtectionEvalResult;                   /* 新保护评估层当前结果 */
extern volatile ProtectionTraceItem gProtectionTrace[PROTECTION_TRACE_SIZE];   /* 新旧保护对比环形记录 */
extern volatile uint8_t gProtectionTraceIndex;                                 /* 环形记录写入位置 */
extern volatile uint16_t gProtectionTraceCount;                                /* 已记录条数，最大为 PROTECTION_TRACE_SIZE */

void ProtectionEval_UpdateTrace(void); /* 周期更新新保护评估结果，并写入对比环形记录 */
#endif