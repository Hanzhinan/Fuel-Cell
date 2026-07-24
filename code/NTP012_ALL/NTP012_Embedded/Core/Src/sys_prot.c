/**
 * @file sys_prot.c
 * @brief 实现电堆保护、自检、报警清除和保护链替代入口。
 *
 * 调用关系：System_StatusSW() 在运行和报警状态周期调用 ProtRun() 并消费返回动作；
 * 慢任务周期调用 FaultSync() 同步 UI 多故障 bitmask 和最后出现的兼容单故障码；
 * 自检阶段调用 Pile_TempSensor_Check()、InH2_PressSensor_Check()；
 * DCDC 运行保护由 DCDC_TEST_Driver 内部错误码负责，本文件只读取该错误码上报 UI，
 * 不直接控制 DCDC PWM，也不直接切换系统状态。
 */
#include "sys_prot.h"

#include <stdint.h>
#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "dcConfig.h"
#include "control_diagnostic.h"
#include "System_Data.h"
#include "param_store.h"
#include "board_param.h"
#include "ADC_Driver.h"
#include "swo_log.h"

volatile ProtectionEvalResult gProtectionEvalResult = {0U}; /* 新保护评估层当前结果，供 Keil Watch/UI 调试查看 */
volatile uint16_t gProtFaultBitsLow = 0U; /* 旧保护条件影子 bitmask，只上报 UI，不参与旧保护动作 */
static volatile uint16_t gProtDcdcTestFault = (uint16_t)DCDC_OK; /* DCDC 故障测试码：非 0 时只注入保护上报链路 */
static uint16_t gProtLastDiagFault = 0U; /* 上一次已记录的外部保护诊断码，避免保护周期重复刷事件 */

/* 报警恢复检查周期，保持旧 SYSTEM_ALARM 中 1s 调用节奏。 */
#define PROT_ALARM_CLEAR_PERIOD_MS 1000U

/* 旧保护条件影子 bitmask 开关：置 0 可关闭多故障 bitmask 影子输出。 */
#define SYS_FAULT_BITS_SHADOW_ON 1U

/* DCDC 测试注入允许的最大原始码，避免测试函数写入无定义故障码。 */
#define PROT_DCDC_TEST_FAULT_MAX ((uint16_t)DCDC_ERR_TIMEOUT)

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
/* 将旧外部保护/报警码映射为统一 UI 上报码。 */
static SystemFaultCode_t SystemMapExternalErrorToFaultCode(System_ExternalError_t externalError);
/* 将 DCDC 原始故障码映射为统一 UI 上报码。 */
static SystemFaultCode_t SystemMapDcdcErrorToFaultCode(DCDC_Error_t dcdcError);
/* 将统一故障码映射为 UI 多故障 bitmask。 */
static uint16_t SystemGetFaultBitMaskLow(SystemFaultCode_t faultCode);
/* 将统一故障码映射为 UI 事件等级。 */
static uint8_t SystemGetFaultSeverity(SystemFaultCode_t faultCode);
/* 将统一故障码映射为 UI 保护来源。 */
static uint16_t SystemGetFaultProtectSource(SystemFaultCode_t faultCode);
/* 将单 bit mask 转成 bit 下标。 */
static uint8_t FaultGetBitIndex(uint16_t faultBitMask);
/* 根据 bit 下标给出兼容单故障码兜底值。 */
static SystemFaultCode_t FaultGetDefaultCode(uint8_t faultBitIndex);
/* 从故障出现顺序缓存里移除一个 bit。 */
static void FaultOrderRemove(uint8_t faultOrder[], uint8_t *faultOrderCount, uint8_t faultBitIndex);
/* 把一个 bit 放到故障出现顺序缓存队尾。 */
static void FaultOrderTouch(uint8_t faultOrder[], uint8_t *faultOrderCount, uint8_t faultBitIndex);
static DiagnosticProtectId ProtGetDiagId(uint16_t faultCode);
static void ProtAlarmRun(void);
static void ProtApplyDcdcFault(const ProtectionEvalResult *result);
static void ProtPublishResult(const ProtectionEvalResult *result);
static void ProtApplyFault(const ProtectionEvalResult *result);
static System_ExternalError_t ProtGetAlarmCode(void);
static void ProtClearAlarmCode(System_ExternalError_t faultCode);

/* 判断当前板级配置是否安装进氢压力传感器。 */
static uint8_t ProtHasInH2PressSensor(void)
{
    const BoardParam *board = BoardParamGet();

    if ((board != NULL) && (board->hasInH2PressureSensor == false))
    {
        /* 未安装进氢压力传感器时，运行保护不能使用该通道的压力值。 */
        return 0U;
    }

    return 1U;
}

/**
 * @brief 设置 DCDC 故障运行时测试码。
 * @param faultCode DCDC 原始故障码；0 表示清除测试码，1~6 表示注入对应 DCDC 故障。
 * @return 无。
 * @note 该函数只让 ProtRun() 读取到测试故障码，用于验证 UI/SWO/保护服务链路；
 *       不写 DCDC_TEST_Driver.c，不直接控制 PWM，也不改变 DCDC 内部真实错误码。
 */
void ProtTestDcdcFault(uint16_t faultCode)
{
    if (faultCode > PROT_DCDC_TEST_FAULT_MAX)
    {
        /* 非法测试码直接忽略，避免调试误写导致 UI 出现无定义故障。 */
        return;
    }

    /* 非 0 后 ProtGetDcdcFault() 会优先返回测试码；写 0 可恢复真实 DCDC 故障读取。 */
    gProtDcdcTestFault = faultCode;
}

/**
 * @brief 清除 DCDC 故障运行时测试码。
 * @param 无。
 * @return 无。
 * @note 清除后保护服务恢复读取 DCDC_TEST_Driver.c 的真实 error_code 和旧兜底码。
 */
void ProtTestClearDcdcFault(void)
{
    gProtDcdcTestFault = (uint16_t)DCDC_OK;
}

/* 读取当前 DCDC 原始故障码：新 DCDC 接口优先，旧全局码只作为兼容兜底。 */
static uint16_t ProtGetDcdcFault(void)
{
    uint16_t dcdcFault = (uint16_t)g_sys_data.error_code;

    if (gProtDcdcTestFault != (uint16_t)DCDC_OK)
    {
        /* 运行时测试码优先，只验证保护上报链路，便于现场不拆硬件触发 DCDC 故障。 */
        return gProtDcdcTestFault;
    }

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

/* 按旧保护分支语义记录保护结果，但不修改状态机或硬件输出。 */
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
     * 这里保留旧保护动作选择规则，避免一级报警覆盖已经确认的二级保护动作。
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

/* 将旧外部保护/报警码映射为重新排序后的统一 UI 上报码。 */
static SystemFaultCode_t SystemMapExternalErrorToFaultCode(System_ExternalError_t externalError)
{
    SystemFaultCode_t faultCode = SYSTEM_FAULT_NONE;

    /* 旧保护码仍作为兼容码保留，这里只做显示层映射，不改变保护动作。 */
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

/* 将单 bit mask 转成 bit 下标；无有效 bit 时返回 SYSTEM_FAULT_BIT_COUNT。 */
static uint8_t FaultGetBitIndex(uint16_t faultBitMask)
{
    uint8_t bitIndex;

    for (bitIndex = 0U; bitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT; bitIndex++)
    {
        if ((faultBitMask & (uint16_t)(1UL << bitIndex)) != 0U)
        {
            return bitIndex;
        }
    }

    return (uint8_t)SYSTEM_FAULT_BIT_COUNT;
}

/* 根据 bit 下标给出兼容单故障码兜底值；UI 当前故障列表仍以 bitmask 为准。 */
static SystemFaultCode_t FaultGetDefaultCode(uint8_t faultBitIndex)
{
    SystemFaultCode_t faultCode = SYSTEM_FAULT_NONE;

    switch ((SystemFaultBit_t)faultBitIndex)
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

/* 从故障出现顺序缓存里移除一个 bit；用于故障恢复后维护“最后仍存在的故障”。 */
static void FaultOrderRemove(uint8_t faultOrder[], uint8_t *faultOrderCount, uint8_t faultBitIndex)
{
    uint8_t readIndex;
    uint8_t writeIndex = 0U;

    if ((faultOrder == NULL) || (faultOrderCount == NULL))
    {
        return;
    }

    for (readIndex = 0U; readIndex < *faultOrderCount; readIndex++)
    {
        if (faultOrder[readIndex] != faultBitIndex)
        {
            faultOrder[writeIndex] = faultOrder[readIndex];
            writeIndex++;
        }
    }

    *faultOrderCount = writeIndex;
}

/* 把一个 bit 放到故障出现顺序缓存队尾；重复出现时先移除再追加。 */
static void FaultOrderTouch(uint8_t faultOrder[], uint8_t *faultOrderCount, uint8_t faultBitIndex)
{
    if ((faultOrder == NULL) || (faultOrderCount == NULL))
    {
        return;
    }

    if (faultBitIndex >= (uint8_t)SYSTEM_FAULT_BIT_COUNT)
    {
        return;
    }

    FaultOrderRemove(faultOrder, faultOrderCount, faultBitIndex);

    if (*faultOrderCount < (uint8_t)SYSTEM_FAULT_BIT_COUNT)
    {
        faultOrder[*faultOrderCount] = faultBitIndex;
        (*faultOrderCount)++;
    }
}

/**
 * @brief 同步保护快照、DCDC 原始错误码和 UI 多故障 bitmask。
 * @param 无。
 * @return 无。
 * @note 本函数只同步故障显示字段，不重新评估保护条件，不直接控制 DCDC、阀或风扇。
 */
void FaultSync(void)
{
    System_ExternalError_t reportExternalError = SYSTEM_EXTERNAL_ERROR_NONE;
    uint16_t serviceExternalCode = gProtectionEvalResult.faultCode; /* 保护服务当前外部故障/报警码。 */
    SystemFaultCode_t externalFaultCode = SYSTEM_FAULT_NONE;
    SystemFaultCode_t dcdcFaultCode = SYSTEM_FAULT_NONE;
    SystemFaultCode_t latestFaultCode = SYSTEM_FAULT_NONE;
    uint16_t dcdcDisplayFault = BAT_realtimeInfo.DcErrFlag;
    uint16_t activeFaultBitsLow = 0U;
    uint16_t activeFaultBitsHigh = 0U;
    uint16_t newFaultBitsLow;
    uint16_t clearedFaultBitsLow;
    uint16_t handledFaultBitsLow = 0U;
    uint16_t faultBitMask;
    uint8_t bitIndex;
    uint8_t latestBitIndex;
    static uint16_t lastFaultBitsLow = 0U;
    static uint8_t faultOrder[SYSTEM_FAULT_BIT_COUNT] = {0U}; /* 当前故障 bit 出现顺序，队尾是最后出现的故障。 */
    static uint8_t faultOrderCount = 0U;                      /* 当前顺序缓存有效数量。 */
    static SystemFaultCode_t faultCodeByBit[SYSTEM_FAULT_BIT_COUNT] = {SYSTEM_FAULT_NONE}; /* 每个 bit 最近一次对应的兼容码。 */

#if (SYS_FAULT_BITS_SHADOW_ON != 0U)
    /* 影子 bitmask 只补充“当前存在的多故障列表”，不决定保护动作。 */
    activeFaultBitsLow |= gProtFaultBitsLow;
#endif

    if (serviceExternalCode != (uint16_t)SYSTEM_EXTERNAL_ERROR_NONE)
    {
        /*
         * 外部兼容单码使用保护服务快照。
         * 旧 BugNumber 只由 ProtSetBug() 同步写入，FaultSync() 不再反读旧码决定当前显示。
         */
        externalFaultCode = SystemMapExternalErrorToFaultCode((System_ExternalError_t)serviceExternalCode);
        reportExternalError = (System_ExternalError_t)serviceExternalCode;
        activeFaultBitsLow |= SystemGetFaultBitMaskLow(externalFaultCode);
    }
    else
    {
        /* 没有保护服务外部码时保持无外部兼容单码；影子 bit 只用于 UI 多故障列表。 */
    }

    if (dcdcDisplayFault != 0U)
    {
        /*
         * DCDC 当前显示故障只看保护服务锁存的 DcErrFlag。
         * 原始 g_sys_data.error_code 可能是上一轮残留，不能直接作为当前 UI 故障。
         */
        dcdcFaultCode = SystemMapDcdcErrorToFaultCode((DCDC_Error_t)dcdcDisplayFault);
        activeFaultBitsLow |= SystemGetFaultBitMaskLow(dcdcFaultCode);
    }

    newFaultBitsLow = (uint16_t)(activeFaultBitsLow & (uint16_t)(~lastFaultBitsLow));
    clearedFaultBitsLow = (uint16_t)(lastFaultBitsLow & (uint16_t)(~activeFaultBitsLow));

    for (bitIndex = 0U; bitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT; bitIndex++)
    {
        faultBitMask = (uint16_t)(1UL << bitIndex);
        if ((clearedFaultBitsLow & faultBitMask) != 0U)
        {
            /* 故障 bit 恢复后从时间顺序缓存移除，避免兼容单故障码继续显示已消失故障。 */
            FaultOrderRemove(faultOrder, &faultOrderCount, bitIndex);
            faultCodeByBit[bitIndex] = SYSTEM_FAULT_NONE;
        }
    }

    if (externalFaultCode != SYSTEM_FAULT_NONE)
    {
        faultBitMask = SystemGetFaultBitMaskLow(externalFaultCode);
        bitIndex = FaultGetBitIndex(faultBitMask);
        if (bitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT)
        {
            if (((newFaultBitsLow & faultBitMask) != 0U) || (faultCodeByBit[bitIndex] != externalFaultCode))
            {
                /* 新 bit 或同 bit 码值变化都按“新出现”处理，例如报警升级成保护。 */
                FaultOrderTouch(faultOrder, &faultOrderCount, bitIndex);
            }
            faultCodeByBit[bitIndex] = externalFaultCode;
            handledFaultBitsLow |= faultBitMask;
        }
    }

    if (dcdcFaultCode != SYSTEM_FAULT_NONE)
    {
        faultBitMask = SystemGetFaultBitMaskLow(dcdcFaultCode);
        bitIndex = FaultGetBitIndex(faultBitMask);
        if (bitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT)
        {
            if (((newFaultBitsLow & faultBitMask) != 0U) || (faultCodeByBit[bitIndex] != dcdcFaultCode))
            {
                /* DCDC 故障也只作为当前 bit 的最新出现事件，不参与优先级排序。 */
                FaultOrderTouch(faultOrder, &faultOrderCount, bitIndex);
            }
            faultCodeByBit[bitIndex] = dcdcFaultCode;
            handledFaultBitsLow |= faultBitMask;
        }
    }

    for (bitIndex = 0U; bitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT; bitIndex++)
    {
        faultBitMask = (uint16_t)(1UL << bitIndex);
        if (((newFaultBitsLow & faultBitMask) != 0U) && ((handledFaultBitsLow & faultBitMask) == 0U))
        {
            /*
             * 多 bit 同周期出现但没有精确单故障码时，给兼容字段一个类别兜底值。
             * UI 当前故障列表仍以 active_fault_bits_low/high 为准。
             */
            faultCodeByBit[bitIndex] = FaultGetDefaultCode(bitIndex);
            FaultOrderTouch(faultOrder, &faultOrderCount, bitIndex);
        }
    }

    if (faultOrderCount > 0U)
    {
        latestBitIndex = faultOrder[faultOrderCount - 1U];
        if (latestBitIndex < (uint8_t)SYSTEM_FAULT_BIT_COUNT)
        {
            latestFaultCode = faultCodeByBit[latestBitIndex];
        }
    }

    g_sys_data.external_error_code = reportExternalError;
    g_sys_data.active_fault_bits_low = activeFaultBitsLow;
    g_sys_data.active_fault_bits_high = activeFaultBitsHigh;
    g_sys_data.active_error_code = latestFaultCode;

    if (latestFaultCode == SYSTEM_FAULT_NONE)
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_NONE;
    }
    else if (SystemGetFaultBitMaskLow(latestFaultCode) >=
             (uint16_t)(1UL << SYSTEM_FAULT_BIT_DCDC_OVER_V))
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_DCDC;
    }
    else
    {
        g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_EXTERNAL;
    }

    /* 单故障兼容字段只表示最后出现的故障；完整当前故障列表由 bitmask 表示。 */
    g_sys_data.active_error_severity = SystemGetFaultSeverity(latestFaultCode);
    g_sys_data.active_protect_source = SystemGetFaultProtectSource(latestFaultCode);

    if (latestFaultCode != SYSTEM_FAULT_NONE)
    {
        /* 最近错误码表示最近一次出现过的故障，用于故障恢复后的追溯，不表示第二高优先级。 */
        g_sys_data.last_error_code = latestFaultCode;
    }

    if ((lastFaultBitsLow == 0U) &&
        (activeFaultBitsLow != 0U) &&
        (g_sys_data.protection_trigger_count < UINT16_MAX))
    {
        g_sys_data.protection_trigger_count++;
    }

    lastFaultBitsLow = activeFaultBitsLow;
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
    const ParamData *param = ParamGetAll();
    float stackUvWarnV;
    float stackUvProtV;
    float stackOvWarnV;
    float stackOvProtV;
    float stackOcWarnA;
    float stackOcProtA;
    float h2UpWarnKpa;
    float h2UpProtKpa;
    float h2OpWarnKpa;
    float h2OpProtKpa;

    if ((input == NULL) || (param == NULL))
    {
        return result;
    }

    /* 在线参数第一阶段只替代阈值来源，默认值仍等于旧宏，保护动作和连续计数不变。 */
    stackUvWarnV = ((float)param->stackUvWarn10x) * 0.1f;
    stackUvProtV = ((float)param->stackUvProtect10x) * 0.1f;
    stackOvWarnV = ((float)param->stackOvWarn10x) * 0.1f;
    stackOvProtV = ((float)param->stackOvProtect10x) * 0.1f;
    stackOcWarnA = ((float)param->stackOcWarn10x) * 0.1f;
    stackOcProtA = ((float)param->stackOcProtect10x) * 0.1f;
    h2UpWarnKpa = (float)param->inH2UpWarnKpa;
    h2UpProtKpa = (float)param->inH2UpProtectKpa;
    h2OpWarnKpa = (float)param->inH2OpWarnKpa;
    h2OpProtKpa = (float)param->inH2OpProtectKpa;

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
    if (input->dcdcVoltageIn >= stackOvProtV)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x80U;
        }
    }
    else if (input->dcdcVoltageIn >= stackOvWarnV)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x40U;
        }
    }
    else if (input->dcdcVoltageIn <= stackUvProtV)
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x20U;
        }
    }
    else if (input->dcdcVoltageIn <= stackUvWarnV)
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

    if (input->dcdcCurrentIn >= stackOcProtA)
    {
        pileCurrTH = ProtectionEval_IncrementLowNibble(pileCurrTH);
        if (pileCurrTH >= 2U)
        {
            pileCurrTH |= 0x80U;
        }
    }
    else if (input->dcdcCurrentIn >= stackOcWarnA)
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

    if ((InH2PressProtSW != 0U) && (ProtHasInH2PressSensor() != 0U))
    {
        if (input->inH2PressureValue >= h2OpProtKpa)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 13U)
            {
                inH2PressureTH |= 0x80U;
            }
        }
        else if (input->inH2PressureValue >= h2OpWarnKpa)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 13U)
            {
                inH2PressureTH |= 0x40U;
            }
        }
        else if (input->inH2PressureValue <= h2UpProtKpa)
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 2U)
            {
                inH2PressureTH |= 0x20U;
            }
        }
        else if (input->inH2PressureValue <= h2UpWarnKpa)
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
    /* 外部电堆欠压/过压保护使用 ADC 驱动层8点中值电压，避免单点毛刺误触发；DCDC 内部保护仍使用原始 DCDC_Voltage_IN。 */
    input.dcdcVoltageIn = stackVoltProtV;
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

/* 按旧电堆保护的码值语义同步保护结果，不在保护层切换系统状态。 */
static void ProtApplyFault(const ProtectionEvalResult *result)
{
    uint16_t faultCode;
    DiagnosticProtectId diagId;
    DiagnosticSeverity severity;

    if ((result == NULL) || (result->faultCode == 0U))
    {
        return;
    }

    faultCode = result->faultCode;
    diagId = ProtGetDiagId(faultCode);
    severity = (result->severity >= 2U) ? kDiagnosticSeverityError : kDiagnosticSeverityWarning;

    /* 兼容故障码统一走 ProtSetBug()，避免旧码、保护快照和 bitmask 脱节。 */
    ProtSetBug((System_ExternalError_t)faultCode);

    if (result->action >= PROTECTION_ACTION_SHUTDOWN_SYSTEM)
    {
        if (faultCode == Pile_UV_Error)
        {
            /* 旧电堆欠压会同步氢系统欠压码，状态跳转交给状态机处理。 */
            BAT_realtimeInfo.systemState = 1U;
            BAT_realtimeInfo.FcuErrCode = Hy_UnderVol;
        }
        else if (faultCode == Pile_OT_Error)
        {
            /* 旧电堆过温会同步氢系统过温码，状态跳转交给状态机处理。 */
            BAT_realtimeInfo.systemState = 1U;
            BAT_realtimeInfo.FcuErrCode = Hy_OverTemp;
        }
        else
        {
        }
    }
    else if (result->action == PROTECTION_ACTION_WARNING)
    {
        /* 一级阈值只写报警码，是否进入 SYSTEM_ALARM 由状态机消费 result->action。 */
    }
    else
    {
    }

    if ((diagId != kDiagnosticProtectNone) && (gProtLastDiagFault != faultCode))
    {
        /* 同一故障持续存在时不重复刷诊断事件，避免 UI 日志被 100ms 保护周期刷爆。 */
        DiagnosticRecordEvent(diagId, severity, (uint8_t)faultCode);
        gProtLastDiagFault = faultCode;
    }
}

/* 同步 DCDC 故障到 UI/诊断字段，不控制 DCDC 本体，也不切换系统状态。 */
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

    /* DCDC 内部已经自行停机；这里仅同步原始故障码，状态机根据 ProtRun() 返回动作处理停机。 */
    BAT_realtimeInfo.DcState = 1U;
    BAT_realtimeInfo.DcErrFlag = dcdcFault;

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
 *       待机态不调用，避免把未开阀、未建压误报成真实保护故障；
 *       本函数不直接切换 BAT_realtimeInfo.systemStatus，状态跳转由状态机统一执行。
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
 * @note 只在新一轮启动或状态明确清故障时调用；不修改旧保护计数、不改变保护动作。
 */
void ProtBitsClear(void)
{
    /* 旧兼容故障码清零后同步清 UI 多故障 bit，避免 UI 短时间显示上一轮故障。 */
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

/**
 * @brief 写入旧保护兼容码并同步保护快照。
 * @param faultCode 旧保护/报警码，取 System_ExternalError_t。
 * @return 无。
 * @note 这是旧兼容码和保护快照的统一出口；不改变保护判断阈值和状态机动作。
 */
void ProtSetBug(System_ExternalError_t faultCode)
{
    SystemFaultCode_t uiFaultCode = SystemMapExternalErrorToFaultCode(faultCode); /* UI 统一故障码，用于推导等级和来源。 */
    uint8_t severity = SystemGetFaultSeverity(uiFaultCode);                       /* 当前故障等级，0=无，1=报警，2=故障。 */

    /* 旧兼容故障码继续保留，保证当前保护链可以随时按旧逻辑回退。 */
    System_ParaStructure.BugNumber = (uint8_t)faultCode;
    ProtBitsMarkCode(faultCode);

    /*
     * BugNumber 只是兼容输出；保护快照才是 FaultSync()/状态机观察到的当前保护结果。
     * 启动失败、自检失败、运行保护都通过本出口同步，避免 FaultSync() 再反读旧码。
     */
    gProtectionEvalResult.faultCode = (uint16_t)faultCode;
    gProtectionEvalResult.faultBitsLow |= ProtectionEval_GetFaultBitFromExternalCode((uint16_t)faultCode);
    gProtectionEvalResult.faultBitsHigh = 0U;
    gProtectionEvalResult.severity = severity;
    gProtectionEvalResult.source = (uint8_t)SystemGetFaultProtectSource(uiFaultCode);

    if (severity == (uint8_t)SYSTEM_FAULT_SEVERITY_WARNING)
    {
        gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_WARNING;
    }
    else if (severity != (uint8_t)SYSTEM_FAULT_SEVERITY_NONE)
    {
        gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_SHUTDOWN_SYSTEM;
    }
    else
    {
        gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_NONE;
    }
}

/**
 * @brief 清除旧保护兼容码并同步清除外部保护快照。
 * @param 无。
 * @return 无。
 * @note 只用于新一轮启动、回到待机等明确清当前故障的场景；不清 DCDC 内部原始故障。
 */
void ProtClearBug(void)
{
    uint16_t dcdcFault = gProtectionEvalResult.dcdcFaultCode; /* 保留 DCDC 原始故障，避免清外部码时误清 DCDC。 */

    /* 清旧兼容故障码时必须同步清影子 bit，避免 UI 继续显示上一轮外部保护。 */
    System_ParaStructure.BugNumber = (uint8_t)SYSTEM_EXTERNAL_ERROR_NONE;
    ProtBitsClear();
    gProtLastDiagFault = 0U;

    /* 清外部保护快照，但不越权清 DCDC 内部真实故障。 */
    gProtectionEvalResult.faultCode = (uint16_t)SYSTEM_EXTERNAL_ERROR_NONE;
    gProtectionEvalResult.faultBitsLow = ProtectionEval_GetFaultBitFromDcdcCode(dcdcFault);
    gProtectionEvalResult.faultBitsHigh = 0U;

    if (dcdcFault != (uint16_t)DCDC_OK)
    {
        gProtectionEvalResult.severity = (uint8_t)SYSTEM_FAULT_SEVERITY_FAULT;
        gProtectionEvalResult.source = (uint8_t)SYSTEM_PROTECT_SOURCE_DCDC;
        gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_SHUTDOWN_SYSTEM;
    }
    else
    {
        gProtectionEvalResult.severity = (uint8_t)SYSTEM_FAULT_SEVERITY_NONE;
        gProtectionEvalResult.source = (uint8_t)SYSTEM_PROTECT_SOURCE_NONE;
        gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_NONE;
    }
}

/**
 * @brief 清除当前故障显示字段。
 * @param 无。
 * @return 无。
 * @note 新一轮开机或人工重试前调用；清当前 UI/保护显示字段和本轮触发次数，保留 last_error_code，
 *       不写 g_sys_data.error_code / DCDC_Fault_num，避免越权清 DCDC 内部真实故障。
 */
void ProtClearCurrentFault(void)
{
    /* 当前故障清理统一放在保护服务，状态机不再直接维护故障显示细节。 */
    ProtClearBug();

    /*
     * 清当前故障时必须同步清保护服务快照。
     * 否则下一次 FaultSync() 会把上一轮 ProtRun() 的故障结果重新写回 UI。
     */
    gProtectionEvalResult.faultCode = (uint16_t)SYSTEM_EXTERNAL_ERROR_NONE;
    gProtectionEvalResult.dcdcFaultCode = (uint16_t)DCDC_OK;
    gProtectionEvalResult.faultBitsLow = 0U;
    gProtectionEvalResult.faultBitsHigh = 0U;
    gProtectionEvalResult.severity = 0U;
    gProtectionEvalResult.source = (uint8_t)SYSTEM_PROTECT_SOURCE_NONE;
    gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_NONE;

    BAT_realtimeInfo.DcState = 0U;
    BAT_realtimeInfo.DcErrFlag = 0U;
    BAT_realtimeInfo.FcuErrCode = 0U;
    g_sys_data.external_error_code = SYSTEM_EXTERNAL_ERROR_NONE;
    g_sys_data.active_error_code = SYSTEM_FAULT_NONE;
    g_sys_data.active_error_source = SYSTEM_ERROR_SOURCE_NONE;
    g_sys_data.active_error_severity = 0U;
    g_sys_data.active_protect_source = SYSTEM_PROTECT_SOURCE_NONE;
    g_sys_data.active_fault_bits_low = 0U;
    g_sys_data.active_fault_bits_high = 0U;
    g_sys_data.protection_trigger_count = 0U;
}

/**
 * @brief 查询当前保护服务是否仍存在故障或报警。
 * @param 无。
 * @return 1U 表示当前存在保护服务结果，0U 表示当前无故障/报警。
 * @note 状态机只关心“有没有故障”；本函数只看保护快照，不再反读旧 BugNumber 兼容输出。
 */
uint8_t ProtHasBug(void)
{
    if ((gProtectionEvalResult.faultCode != (uint16_t)SYSTEM_EXTERNAL_ERROR_NONE) ||
        (gProtectionEvalResult.dcdcFaultCode != (uint16_t)DCDC_OK) ||
        (gProtectionEvalResult.action != (uint8_t)PROTECTION_ACTION_NONE))
    {
        /* 运行保护以 ProtRun() 的当前快照为准，避免状态机反读旧 BugNumber。 */
        return 1U;
    }

    return 0U;
}

/**
 * @brief 记录启动失败对应的旧保护码和诊断事件。
 * @param blockReason 启动失败原因，取 UI_START_BLOCK_xxx。
 * @return 无。
 * @note 只把启动失败原因映射到旧保护码；停 DCDC、关阀和状态跳转仍由状态机执行。
 */
void ProtRecordStartFail(uint16_t blockReason)
{
    System_ExternalError_t faultCode = SYSTEM_EXTERNAL_ERROR_NONE; /* 启动失败映射出的旧保护码。 */
    DiagnosticProtectId diagId = kDiagnosticProtectNone;          /* 启动失败对应的诊断来源。 */

    switch (blockReason)
    {
    case UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT:
        faultCode = Pile_TempSensor_Error;
        diagId = kDiagnosticProtectSelfTestPileTemp;
        break;

    case UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT:
        faultCode = InH2_PressSensor_Error;
        diagId = kDiagnosticProtectSelfTestInH2Press;
        break;

    case UI_START_BLOCK_IN_H2_PRESSURE_LOW:
        faultCode = InH2_UP_Error;
        diagId = kDiagnosticProtectInH2UnderPressure;
        break;

    case UI_START_BLOCK_STACK_VOLTAGE_LOW:
    case UI_START_BLOCK_DCDC_NOT_ALLOWED:
        faultCode = Pile_UV_Error;
        diagId = kDiagnosticProtectPileUnderVoltage;
        break;

    default:
        faultCode = SYSTEM_EXTERNAL_ERROR_NONE;
        diagId = kDiagnosticProtectNone;
        break;
    }

    if (faultCode != SYSTEM_EXTERNAL_ERROR_NONE)
    {
        /* 启动失败沿用旧保护码出口，保证 BugNumber、统一故障码和 bitmask 同一时刻同步。 */
        ProtSetBug(faultCode);
        if (diagId != kDiagnosticProtectNone)
        {
            DiagnosticRecordEvent(diagId, kDiagnosticSeverityError, (uint8_t)faultCode);
        }
    }
}

/**
 * @brief 清理待机态残留的运行保护码。
 * @param 无。
 * @return 无。
 * @note 电堆欠压和进氢欠压只能由运行/报警态保护链产生；回到待机后清掉残留，避免 UI 显示上一轮故障。
 */
void ProtClearStandbyFault(void)
{
    switch ((System_ExternalError_t)gProtectionEvalResult.faultCode)
    {
    case Pile_UV_Warning:
    case Pile_UV_Error:
    case InH2_UP_Warning:
    case InH2_UP_Error:
        /* 待机态只按保护快照清运行残留故障，BugNumber 只作为 ProtClearBug() 内部兼容输出同步清除。 */
        ProtClearBug();
        BAT_realtimeInfo.FcuErrCode = 0U;
        sys_error = 0U;
        break;

    default:
        break;
    }
}

/**
 * @brief 获取当前需要恢复判断的报警码。
 * @param 无。
 * @return 当前一级报警码；没有一级报警时返回 SYSTEM_EXTERNAL_ERROR_NONE。
 * @note 报警恢复只看 ProtRun() 快照；BugNumber 只是旧 UI 兼容输出，不参与恢复判断。
 */
static System_ExternalError_t ProtGetAlarmCode(void)
{
    System_ExternalError_t alarmCode = (System_ExternalError_t)gProtectionEvalResult.faultCode;

    switch (alarmCode)
    {
    case Pile_OV_Warning:
    case Pile_UV_Warning:
    case Pile_OC_Warning:
    case Pile_OT_Warning:
    case InH2_OP_Warning:
    case InH2_UP_Warning:
        /* 当前保护快照仍有一级报警，报警恢复以快照为准。 */
        return alarmCode;

    default:
        break;
    }

    return SYSTEM_EXTERNAL_ERROR_NONE;
}

/**
 * @brief 清除已恢复的一级报警码。
 * @param faultCode 需要恢复的一级报警码，取 System_ExternalError_t。
 * @return 无。
 * @note 只清当前报警类别，不清二级保护；保护快照和旧兼容码同时清，避免 UI 残留上一轮报警。
 */
static void ProtClearAlarmCode(System_ExternalError_t faultCode)
{
    uint16_t faultBitMask = ProtectionEval_GetFaultBitFromExternalCode((uint16_t)faultCode); /* 当前报警对应的 UI bit。 */

    ProtBitsClearCode(faultCode);

    if (gProtectionEvalResult.faultCode == (uint16_t)faultCode)
    {
        /*
         * 报警恢复后先清保护快照，随后 ProtRun() 会用本轮采样结果重新发布。
         * 这样状态机不需要再反读 BugNumber 判断报警是否恢复。
         */
        gProtectionEvalResult.faultCode = (uint16_t)SYSTEM_EXTERNAL_ERROR_NONE;
        gProtectionEvalResult.faultBitsLow &= (uint16_t)(~faultBitMask);
        gProtectionEvalResult.severity = 0U;
        gProtectionEvalResult.source = (uint8_t)SYSTEM_PROTECT_SOURCE_NONE;
        gProtectionEvalResult.action = (uint8_t)PROTECTION_ACTION_NONE;
    }

    if (System_ParaStructure.BugNumber == (uint8_t)faultCode)
    {
        /* BugNumber 只作为旧 UI 兼容输出，当前报警恢复时同步清除即可。 */
        System_ParaStructure.BugNumber = (uint8_t)SYSTEM_EXTERNAL_ERROR_NONE;
    }

    if (gProtLastDiagFault == (uint16_t)faultCode)
    {
        /* 当前报警已经恢复后，允许下一次同类新报警重新记录诊断事件。 */
        gProtLastDiagFault = 0U;
    }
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

    if (ProtHasInH2PressSensor() == 0U)
    {
        /* 板级配置声明未安装时，自检直接通过，避免把“未装传感器”报成“传感器故障”。 */
        return SUCCESS;
    }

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
    System_ExternalError_t alarmCode = SYSTEM_EXTERNAL_ERROR_NONE; /* 当前待恢复判断的一级报警码。 */
    const ParamData *param = ParamGetAll();
    float stackUvWarnV;
    float stackOvWarnV;
    float stackOcWarnA;
    float h2UpWarnKpa;
    float h2OpWarnKpa;

    if ((nowTick - lastAlarmTick) < PROT_ALARM_CLEAR_PERIOD_MS)
    {
        /* 报警恢复不需要高频判断，避免状态在阈值附近快速抖动。 */
        return;
    }

    if (param == NULL)
    {
        /* 参数表正常由 main 初始化；若异常为空，保持当前报警不清除，避免误恢复。 */
        return;
    }

    /* 报警恢复也使用在线参数阈值，保证保护触发和报警清除边界一致。 */
    stackUvWarnV = ((float)param->stackUvWarn10x) * 0.1f;
    stackOvWarnV = ((float)param->stackOvWarn10x) * 0.1f;
    stackOcWarnA = ((float)param->stackOcWarn10x) * 0.1f;
    h2UpWarnKpa = (float)param->inH2UpWarnKpa;
    h2OpWarnKpa = (float)param->inH2OpWarnKpa;

    lastAlarmTick = nowTick;
    alarmCode = ProtGetAlarmCode();

    if ((stackVoltProtV < stackOvWarnV) && (stackVoltProtV > stackUvWarnV))
    {
        if ((alarmCode == Pile_OV_Warning) || (alarmCode == Pile_UV_Warning))
        {
            ProtClearAlarmCode(alarmCode);
        }
    }

    if (DCDC_Current_IN < stackOcWarnA)
    {
        if (alarmCode == Pile_OC_Warning)
        {
            ProtClearAlarmCode(alarmCode);
        }
    }

    if (Pile_Temperature < SYS_PROT_STACK_TEMP_WARN_C)
    {
        if (alarmCode == Pile_OT_Warning)
        {
            ProtClearAlarmCode(alarmCode);
        }
    }

    if ((ProtHasInH2PressSensor() != 0U) &&
        (inH2Pressure < h2OpWarnKpa) &&
        (inH2Pressure > h2UpWarnKpa))
    {
        if ((alarmCode == InH2_OP_Warning) || (alarmCode == InH2_UP_Warning))
        {
            ProtClearAlarmCode(alarmCode);
        }
    }
    else if (ProtHasInH2PressSensor() == 0U)
    {
        if ((alarmCode == InH2_OP_Warning) || (alarmCode == InH2_UP_Warning))
        {
            /* 传感器未安装后不再保留旧进氢压力报警，避免切换硬件配置后 UI 残留旧报警。 */
            ProtClearAlarmCode(alarmCode);
        }
    }
    else
    {
    }

}
