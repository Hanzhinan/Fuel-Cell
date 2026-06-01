/**
 * @file sys_prot.h
 * @brief 系统保护接口声明，提供传感器自检、运行保护和故障 bitmask 同步入口。
 *
 * 调用关系：主状态机周期调用 ProtRun() 执行电堆/进氢压力保护；
 * 上电自检阶段调用 Pile_TempSensor_Check() 和 InH2_PressSensor_Check()；
 * DCDC 保护由 DCDC_TEST_Driver 内部错误码上报，本文件不再保留旧 DCDC 空保护入口。
 */
#ifndef __SYS_PROT_H
#define __SYS_PROT_H

#include "stm32f4xx_hal.h"
#include "System_Data.h"

/* 电堆高温报警阈值，单位 degC；达到后只报警，保护动作由 ProtRun() 连续计数确认。 */
#define SYS_PROT_STACK_TEMP_WARN_C 62

/* 电堆高温保护阈值，单位 degC；连续触发后进入保护关机。 */
#define SYS_PROT_STACK_TEMP_SHUTDOWN_C 65

/* 电堆低温保护阈值，单位 degC；用于启动后运行态低温保护。 */
#define SYS_PROT_STACK_TEMP_LOW_C 5

/* 电堆输入过流报警阈值，单位 A；超过该值连续确认后只报警。 */
#define SYS_PROT_STACK_CURRENT_WARN_A 15.0f

/* 电堆输入过流保护阈值，单位 A；超过该值连续确认后进入保护关机。 */
#define SYS_PROT_STACK_CURRENT_SHUTDOWN_A 16.0f

/* 电堆输入过压报警阈值，单位 V；用于当前 DCDC 输入/电堆侧电压保护。 */
#define SYS_PROT_STACK_VOLTAGE_HIGH_WARN_V 50.0f

/* 电堆输入过压保护阈值，单位 V；连续触发后进入保护关机。 */
#define SYS_PROT_STACK_VOLTAGE_HIGH_SHUTDOWN_V 58.0f

/* 电堆输入欠压报警阈值，单位 V；当前运行态低于该值会报警。 */
#define SYS_PROT_STACK_VOLTAGE_LOW_WARN_V 15.0f

/* 电堆输入欠压保护阈值，单位 V；当前运行态低于该值会保护关机。 */
#define SYS_PROT_STACK_VOLTAGE_LOW_SHUTDOWN_V 14.5f

/* 进氢压力过压报警阈值，单位 kPa。 */
#define SYS_PROT_IN_H2_PRESSURE_HIGH_WARN_KPA 200.0f

/* 进氢压力过压保护阈值，单位 kPa。 */
#define SYS_PROT_IN_H2_PRESSURE_HIGH_SHUTDOWN_KPA 210.0f

/* 进氢压力欠压报警阈值，单位 kPa。 */
#define SYS_PROT_IN_H2_PRESSURE_LOW_WARN_KPA 120.0f

/* 进氢压力欠压保护阈值，单位 kPa。 */
#define SYS_PROT_IN_H2_PRESSURE_LOW_SHUTDOWN_KPA 110.0f

#define sensor_success_num 3        /* 传感器自检连续成功次数阈值 */
/* DCDC 故障注入开关：默认关闭，只用于验证 UI/Modbus 的 DCDC 故障上报链路。 */
#define PROT_DCDC_FAULT_INJECT_ENABLE 0U
/* DCDC 故障注入码：打开注入开关后，保护服务会按该原始码模拟 DCDC 故障。 */
#define PROT_DCDC_FAULT_INJECT_CODE DCDC_ERR_INPUT_UNDER_V

ErrorStatus Pile_TempSensor_Check(void); /* 电堆温度传感器自检 */
ErrorStatus InH2_PressSensor_Check(void);/* 进氢压力传感器自检 */

void ProtBitsClear(void);                /* 清除 UI 多故障 bitmask 影子缓存，不修改旧保护 BugNumber */
void ProtBitsMarkCode(System_ExternalError_t faultCode);  /* 按旧保护码置位 UI 多故障 bitmask，不改变旧保护动作 */
void ProtBitsClearCode(System_ExternalError_t faultCode); /* 按旧保护码清除 UI 多故障 bitmask，用于报警恢复同步 */

/* 保护评估建议动作：ProtRun() 根据该动作同步旧状态机和 UI 字段。 */
typedef enum
{
    PROTECTION_ACTION_NONE = 0U,             /* 无动作 */
    PROTECTION_ACTION_WARNING = 1U,          /* 仅报警 */
    PROTECTION_ACTION_BLOCK_DCDC_START = 2U, /* 阻止 DCDC 启动 */
    PROTECTION_ACTION_STOP_DCDC = 3U,        /* 停止 DCDC */
    PROTECTION_ACTION_SHUTDOWN_SYSTEM = 4U   /* 系统保护关机 */
} ProtectionAction_t;

/* 保护评估当前结果快照：供 UI、SWO 和 Keil Watch 观察，不作为单独状态机。 */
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

ProtectionEvalResult ProtRun(void); /* 新保护执行入口：评估运行态保护条件，并按旧动作语义写状态机和 UI 字段 */

extern volatile ProtectionEvalResult gProtectionEvalResult;                   /* 新保护评估层当前结果 */
extern volatile uint16_t gProtFaultBitsLow;                                   /* 旧保护条件影子 bitmask，只用于 UI 多故障显示，不参与保护动作 */

#endif
