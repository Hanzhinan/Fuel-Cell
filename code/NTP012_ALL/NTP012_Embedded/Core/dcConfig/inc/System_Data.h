/**
 * @file System_Data.h
 * @brief 定义系统状态机、DCDC、Modbus/UI 之间共享的数据接口和统一故障码。
 *
 * 本文件只放共享类型、枚举和全局接口声明，不直接执行保护动作。DCDC 内部仍使用
 * DCDC_Error_t，外部旧保护链仍使用 System_ExternalError_t，SystemFaultCode_t 是
 * 重新排序后的统一上报码，供 Modbus、UI 和诊断显示使用。
 */
#ifndef __SYSTEM_DATA_H
#define __SYSTEM_DATA_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief DCDC 原始错误码。
 * @note  数值保留 DCDC_TEST_Driver.c 当前运行逻辑使用的原始定义，不在统一码重排时修改。
 */
typedef enum
{
    DCDC_OK = 0,                 // 无故障
    DCDC_ERR_OVER_V = 1,         // DCDC 输出过压
    DCDC_ERR_OVER_I = 2,         // DCDC 过流
    DCDC_ERR_REVERSE_C = 3,      // DCDC 反流保护
    DCDC_ERR_OTP = 4,            // DCDC 过温保护
    DCDC_ERR_INPUT_UNDER_V = 5,  // DCDC 输入欠压
    DCDC_ERR_TIMEOUT = 6         // DCDC 超时或内部逻辑超时
} DCDC_Error_t;

/**
 * @brief 外部状态机旧保护/报警码。
 * @note  只保留当前真实硬件和旧保护链会产生的码，用于映射到统一故障码。
 */
typedef enum
{
    SYSTEM_EXTERNAL_ERROR_NONE = 0x00, // 无外部保护/报警
    Pile_OC_Warning = 0x02,            // 电堆过流报警
    Pile_UV_Warning = 0x03,            // 电堆欠压报警
    Pile_OV_Warning = 0x04,            // 电堆过压报警
    Pile_OT_Warning = 0x05,            // 电堆过温报警
    InH2_OP_Warning = 0x06,            // 进氢过压报警
    InH2_UP_Warning = 0x07,            // 进氢欠压报警
    Pile_OC_Error = 0x84,              // 电堆过流保护
    Pile_UV_Error = 0x85,              // 电堆欠压保护
    Pile_OV_Error = 0x86,              // 电堆过压保护
    Pile_OT_Error = 0x87,              // 电堆过温保护
    Pile_UT_Error = 0x88,              // 电堆低温保护
    Pile_TempSensor_Error = 0x89,      // 电堆温度传感器故障
    InH2_OP_Error = 0x8B,              // 进氢过压保护
    InH2_UP_Error = 0x8C,              // 进氢欠压保护
    InH2_PressSensor_Error = 0x8F      // 进氢压力传感器故障
} System_ExternalError_t;

/**
 * @brief 系统统一故障上报码。
 * @note  该枚举只用于 UI、Modbus 和诊断显示，不直接作为 DCDC 或旧保护链的控制条件。
 */
typedef enum
{
    SYSTEM_FAULT_NONE = 0x0000U,                  // 无故障

    SYSTEM_FAULT_STACK_OV_WARN = 0x0101U,         // 电堆过压报警
    SYSTEM_FAULT_STACK_OV_PROTECT = 0x0102U,      // 电堆过压保护
    SYSTEM_FAULT_STACK_UV_WARN = 0x0103U,         // 电堆欠压报警
    SYSTEM_FAULT_STACK_UV_PROTECT = 0x0104U,      // 电堆欠压保护
    SYSTEM_FAULT_STACK_OC_WARN = 0x0105U,         // 电堆过流报警
    SYSTEM_FAULT_STACK_OC_PROTECT = 0x0106U,      // 电堆过流保护
    SYSTEM_FAULT_STACK_OT_WARN = 0x0107U,         // 电堆过温报警
    SYSTEM_FAULT_STACK_OT_PROTECT = 0x0108U,      // 电堆过温保护
    SYSTEM_FAULT_STACK_UT_PROTECT = 0x0109U,      // 电堆低温保护
    SYSTEM_FAULT_STACK_TEMP_SENSOR = 0x010AU,     // 电堆温度传感器故障
    SYSTEM_FAULT_EXTERNAL_UNKNOWN = 0x01FFU,      // 未映射的外部保护/报警码

    SYSTEM_FAULT_H2_IN_OP_WARN = 0x0201U,         // 进氢过压报警
    SYSTEM_FAULT_H2_IN_OP_PROTECT = 0x0202U,      // 进氢过压保护
    SYSTEM_FAULT_H2_IN_UP_WARN = 0x0203U,         // 进氢欠压报警
    SYSTEM_FAULT_H2_IN_UP_PROTECT = 0x0204U,      // 进氢欠压保护
    SYSTEM_FAULT_H2_IN_PRESS_SENSOR = 0x0205U,    // 进氢压力传感器故障

    SYSTEM_FAULT_DCDC_OVER_V = 0x0301U,           // DCDC 输出过压
    SYSTEM_FAULT_DCDC_OVER_I = 0x0302U,           // DCDC 过流
    SYSTEM_FAULT_DCDC_REVERSE_C = 0x0303U,        // DCDC 反流保护
    SYSTEM_FAULT_DCDC_OTP = 0x0304U,              // DCDC 过温保护
    SYSTEM_FAULT_DCDC_INPUT_UV = 0x0305U,         // DCDC 输入欠压
    SYSTEM_FAULT_DCDC_TIMEOUT = 0x0306U,          // DCDC 超时或内部逻辑超时
    SYSTEM_FAULT_DCDC_UNKNOWN = 0x03FFU           // 未映射的 DCDC 内部故障码
} SystemFaultCode_t;

/**
 * @brief 统一故障来源。
 * @note  来源只说明 active_error_code 从哪条旧链路映射而来，便于 UI 判断故障归属。
 */
typedef enum
{
    SYSTEM_ERROR_SOURCE_NONE = 0U,     // 当前无错误
    SYSTEM_ERROR_SOURCE_EXTERNAL = 1U, // active_error_code 来自外部保护/报警码
    SYSTEM_ERROR_SOURCE_DCDC = 2U      // active_error_code 来自 DCDC 内部错误码
} System_ErrorSource_t;

/**
 * @brief UI 故障严重等级。
 * @note  数值直接通过 Modbus v5 上报：0=无故障，1=报警，2=保护/故障。
 */
typedef enum
{
    SYSTEM_FAULT_SEVERITY_NONE = 0U,    // 无故障
    SYSTEM_FAULT_SEVERITY_WARNING = 1U, // 报警，不一定关机
    SYSTEM_FAULT_SEVERITY_FAULT = 2U    // 保护或故障，需要停机或阻止运行
} SystemFaultSeverity_t;

/**
 * @brief UI 保护来源。
 * @note  编号与影子保护 source 保持一致，但这里表示真实统一故障出口的来源。
 */
typedef enum
{
    SYSTEM_PROTECT_SOURCE_NONE = 0U,               // 无保护来源
    SYSTEM_PROTECT_SOURCE_STACK_OV = 1U,           // 电堆过压
    SYSTEM_PROTECT_SOURCE_STACK_UV = 2U,           // 电堆欠压
    SYSTEM_PROTECT_SOURCE_STACK_OC = 3U,           // 电堆过流
    SYSTEM_PROTECT_SOURCE_STACK_OT = 4U,           // 电堆过温
    SYSTEM_PROTECT_SOURCE_STACK_UT = 5U,           // 电堆低温
    SYSTEM_PROTECT_SOURCE_IN_H2_OP = 6U,           // 进氢过压
    SYSTEM_PROTECT_SOURCE_IN_H2_UP = 7U,           // 进氢欠压
    SYSTEM_PROTECT_SOURCE_DCDC = 13U,              // DCDC 内部故障
    SYSTEM_PROTECT_SOURCE_STACK_TEMP_SENSOR = 20U, // 电堆温度传感器故障
    SYSTEM_PROTECT_SOURCE_IN_H2_SENSOR = 21U,      // 进氢压力传感器故障
    SYSTEM_PROTECT_SOURCE_UNKNOWN = 0xFFFFU        // 未映射来源
} SystemProtectSource_t;

/**
 * @brief UI 当前故障 bitmask 位定义。
 * @note  该 bitmask 表示当前仍存在的故障类别；同一类别的报警/保护共用一个 bit，具体码值仍由 active_error_code/last_error_code 保留。
 */
typedef enum
{
    SYSTEM_FAULT_BIT_STACK_OV = 0U,          // 电堆过压
    SYSTEM_FAULT_BIT_STACK_UV = 1U,          // 电堆欠压
    SYSTEM_FAULT_BIT_STACK_OC = 2U,          // 电堆过流
    SYSTEM_FAULT_BIT_STACK_OT = 3U,          // 电堆过温
    SYSTEM_FAULT_BIT_STACK_UT = 4U,          // 电堆低温
    SYSTEM_FAULT_BIT_STACK_TEMP_SENSOR = 5U, // 电堆温度传感器故障
    SYSTEM_FAULT_BIT_H2_IN_OP = 6U,          // 进氢过压
    SYSTEM_FAULT_BIT_H2_IN_UP = 7U,          // 进氢欠压
    SYSTEM_FAULT_BIT_H2_IN_PRESS_SENSOR = 8U,// 进氢压力传感器故障
    SYSTEM_FAULT_BIT_DCDC_OVER_V = 9U,       // DCDC 输出过压
    SYSTEM_FAULT_BIT_DCDC_OVER_I = 10U,      // DCDC 过流
    SYSTEM_FAULT_BIT_DCDC_REVERSE_C = 11U,   // DCDC 反流
    SYSTEM_FAULT_BIT_DCDC_OTP = 12U,         // DCDC 过温
    SYSTEM_FAULT_BIT_DCDC_INPUT_UV = 13U,    // DCDC 输入欠压
    SYSTEM_FAULT_BIT_DCDC_TIMEOUT = 14U,     // DCDC 超时
    SYSTEM_FAULT_BIT_DCDC_UNKNOWN = 15U,     // DCDC 未知故障
    SYSTEM_FAULT_BIT_COUNT = 16U             // 当前 bitmask 已定义的故障位数量
} SystemFaultBit_t;

/**
 * @brief 共享数据接口结构体。
 * @note  Main 循环周期性刷新外部保护和 UI 上报字段；DCDC 只更新自身测量值和错误码。
 */
typedef struct
{
    /* 状态机写入、DCDC 读取：控制 DCDC 目标。 */
    volatile bool enable_cmd;    // DCDC 开启使能
    volatile float target_v;     // 期望输出电压，单位 V
    volatile float target_i_lim; // 期望电流限制，单位 A

    /* DCDC 写入、状态机读取：DCDC 实时反馈。 */
    volatile bool is_running;    // DCDC 实际运行状态
    volatile float measure_v;    // 实测输出电压，单位 V
    volatile float measure_i;    // 实测输出电流，单位 A
    volatile bool is_dcm;        // 当前是否处于 DCM 断续模式
    volatile float dcm_adj_gain; // DCM 下的转换增益
    volatile DCDC_Error_t error_code; // DCDC 原始错误码

    /* 统一故障出口：Modbus/UI 的真实故障字段只能从这里取值。 */
    volatile System_ExternalError_t external_error_code; // 外部状态机保护/报警码
    volatile SystemFaultCode_t active_error_code;        // 当前统一故障上报码
    volatile SystemFaultCode_t last_error_code;          // 最近一次非零统一故障上报码
    volatile System_ErrorSource_t active_error_source;   // 当前汇总错误来源
    volatile uint8_t active_error_severity;              // 当前统一故障严重等级，取 SystemFaultSeverity_t
    volatile uint16_t active_protect_source;             // 当前真实保护来源，取 SystemProtectSource_t
    volatile uint16_t active_fault_bits_low;             // 当前所有故障 bit0~bit15，取 SystemFaultBit_t
    volatile uint16_t active_fault_bits_high;            // 当前所有故障 bit16~bit31，预留扩展
    volatile uint16_t protection_trigger_count;          // 上电后真实故障从无到有的触发次数
} System_Interface_t;

/* 全局系统接口实例：在 main.c 中定义，其它模块通过 extern 访问。 */
extern System_Interface_t g_sys_data;

#endif /* __SYSTEM_DATA_H */
