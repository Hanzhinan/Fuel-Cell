/**
 * @file sys_prot.c
 * @brief 实现电堆保护、自检、报警清除和新旧保护链影子对比。
 *
 * 调用关系：System_StatusSW() 在运行和报警状态周期调用 Pile_Protect()；
 * 自检阶段调用 Pile_TempSensor_Check()、InH2_PressSensor_Check()；
 * 100ms 采样任务调用 ProtectionEval_UpdateTrace()，用于 UI/SWO/Keil Watch
 * 对比旧保护动作和新保护评估结果。DCDC 运行保护由 DCDC_TEST_Driver 内部错误码负责，
 * 本文件只读取该错误码参与影子对比，不直接控制 DCDC PWM。
 */
#include "sys_prot.h"

#include "Sys_Config.h"
#include "sys_ctrl.h"
#include "dcConfig.h"
#include "control_diagnostic.h"
#include "System_Data.h"
#include "swo_log.h"

volatile ProtectionEvalResult gProtectionEvalResult = {0U}; /* 新保护评估层当前结果，供 Keil Watch/UI 调试查看 */
volatile ProtectionTraceItem gProtectionTrace[PROTECTION_TRACE_SIZE] = {0U}; /* 新旧保护链对比环形记录 */
volatile uint8_t gProtectionTraceIndex = 0U; /* gProtectionTrace 当前写入下标 */
volatile uint16_t gProtectionTraceCount = 0U; /* gProtectionTrace 已写入条数 */
volatile uint8_t gProtectionCompareValid = 0U; /* 当前对比结果是否具备真实硬件意义 */
volatile uint16_t gProtectionCompareMismatchReason = PROTECTION_MISMATCH_NONE; /* 最新一次新旧保护差异原因 */
volatile uint16_t gProtectionCompareMismatchCount = 0U; /* 新旧保护差异累计次数 */

typedef struct
{
    uint16_t internalDcdcFault; /* DCDC 内部状态机错误码 */
    float dcdcVoltageIn;        /* DCDC 输入/电堆电压，单位 V */
    float dcdcCurrentIn;        /* DCDC 输入/电堆电流，单位 A */
    int16_t pileTemperature;    /* 电堆温度，单位 degC */
    float inH2PressureValue;    /* 进氢压力，单位按原阈值 */
} ProtectionEvalInput;

typedef struct
{
    uint8_t caseId;             /* 自测用例编号 */
    uint16_t expectedFaultCode; /* 期望主故障/报警码 */
    uint16_t expectedDcdcFault; /* 期望 DCDC 内部故障码 */
    uint8_t expectedAction;     /* 期望动作，取 ProtectionAction_t */
    ProtectionEvalInput input;  /* 自测输入，不写入真实采样变量 */
} ProtectionSelfTestCase;

/* 当前电源单测模式下旧保护链没有完整按实物流程执行，只能验证对比链路是否工作。 */
static uint8_t ProtectionEval_IsCompareValid(void)
{
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
    return 0U;
#else
    return 1U;
#endif
}

/* 判断旧状态机状态是否已经进入保护/关机类状态。 */
static uint8_t ProtectionEval_IsProtectStatus(uint8_t status)
{
    return ((status == SYSTEM_SHUTTING_DOWN) ||
            (status == SYSTEM_PROTECT_SHUTDOWN) ||
            (status == SYSTEM_CRITICAL_SHUTDOWN) ||
            (status == SYSTEM_STARTUP_FAILURE)) ? 1U : 0U;
}

/* 判断当前状态是否允许执行运行态保护评估。 */
static uint8_t ProtectionEval_IsRuntimeProtectStatus(uint8_t status)
{
    return ((status == SYSTEM_RUNNING) || (status == SYSTEM_ALARM)) ? 1U : 0U;
}

static uint16_t ProtectionEval_GetFaultBitFromExternalCode(uint16_t faultCode);
static uint16_t ProtectionEval_GetFaultBitFromDcdcCode(uint16_t dcdcFaultCode);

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

    result->faultCode = faultCode;
    result->source = source;
    result->faultBitsLow |= ProtectionEval_GetFaultBitFromExternalCode(faultCode);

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

/* 按 Pile_Protect() 和 DCDC 内部错误码做影子评估；只计算，不执行保护动作。 */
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

    /* 以下逻辑镜像旧 Pile_Protect()：保留连续计数阈值，但不写 System_Start / sys_error。 */
    if (input->dcdcVoltageIn >= PileVoltTHMax[1])
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x80U;
        }
    }
    else if (input->dcdcVoltageIn >= PileVoltTHMax[0])
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x40U;
        }
    }
    else if (input->dcdcVoltageIn <= PileVoltTHMin[1])
    {
        pileVoltTH = ProtectionEval_IncrementLowNibble(pileVoltTH);
        if (pileVoltTH >= 2U)
        {
            pileVoltTH |= 0x20U;
        }
    }
    else if (input->dcdcVoltageIn <= PileVoltTHMin[0])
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

    if (input->dcdcCurrentIn >= PileCurrTHMax[1])
    {
        pileCurrTH = ProtectionEval_IncrementLowNibble(pileCurrTH);
        if (pileCurrTH >= 2U)
        {
            pileCurrTH |= 0x80U;
        }
    }
    else if (input->dcdcCurrentIn >= PileCurrTHMax[0])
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

    if (input->pileTemperature >= PileTempTHMax[1])
    {
        pileTempTH = ProtectionEval_IncrementLowNibble(pileTempTH);
        if (pileTempTH >= 11U)
        {
            pileTempTH |= 0x80U;
        }
    }
    else if (input->pileTemperature >= PileTempTHMax[0])
    {
        pileTempTH = ProtectionEval_IncrementLowNibble(pileTempTH);
        if (pileTempTH >= 11U)
        {
            pileTempTH |= 0x40U;
        }
    }
    else if (input->pileTemperature <= PileTempTHMin)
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
        if (input->inH2PressureValue >= InH2PressureTHMax[1])
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 13U)
            {
                inH2PressureTH |= 0x80U;
            }
        }
        else if (input->inH2PressureValue >= InH2PressureTHMax[0])
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 13U)
            {
                inH2PressureTH |= 0x40U;
            }
        }
        else if (input->inH2PressureValue <= InH2PressureTHMin[1])
        {
            inH2PressureTH = ProtectionEval_IncrementLowNibble(inH2PressureTH);
            if (inH2PressureTH >= 2U)
            {
                inH2PressureTH |= 0x20U;
            }
        }
        else if (input->inH2PressureValue <= InH2PressureTHMin[0])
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

    input.internalDcdcFault = (uint16_t)DCDC_Fault_num;
    input.dcdcVoltageIn = DCDC_Voltage_IN;
    input.dcdcCurrentIn = DCDC_Current_IN;
    input.pileTemperature = Pile_Temperature;
    input.inH2PressureValue = inH2Pressure;

    return ProtectionEval_EvaluateInput(&input);
}

#if (PROTECTION_SOFTWARE_SELFTEST_ENABLE != 0U)
/* 在两个阈值中间取一个安全值，阈值未初始化时使用 fallback。 */
static float ProtectionSelfTest_MidFloat(float low, float high, float fallback)
{
    if (high > low)
    {
        return (low + high) * 0.5f;
    }

    return fallback;
}

/* 生成一组尽量不触发保护的基准输入，只用于软件自测。 */
static ProtectionEvalInput ProtectionSelfTest_MakeSafeInput(void)
{
    ProtectionEvalInput input = {0U};

    input.internalDcdcFault = 0U;
    input.dcdcVoltageIn = ProtectionSelfTest_MidFloat(PileVoltTHMin[0], PileVoltTHMax[0], 20.0f);
    input.dcdcCurrentIn = (PileCurrTHMax[0] > 1.0f) ? (PileCurrTHMax[0] * 0.5f) : 0.0f;
    input.pileTemperature = (PileTempTHMax[0] > PileTempTHMin) ?
                            (int16_t)((PileTempTHMax[0] + PileTempTHMin) / 2) : 25;
    input.inH2PressureValue = ProtectionSelfTest_MidFloat(InH2PressureTHMin[0], InH2PressureTHMax[0], 120.0f);

    return input;
}

/* 构造单条保护自测用例；返回 1 表示用例有效。 */
static uint8_t ProtectionSelfTest_MakeCase(uint8_t caseIndex, ProtectionSelfTestCase *testCase)
{
    ProtectionEvalInput safeInput;

    if (testCase == NULL)
    {
        return 0U;
    }

    safeInput = ProtectionSelfTest_MakeSafeInput();
    testCase->caseId = caseIndex;
    testCase->expectedFaultCode = 0U;
    testCase->expectedDcdcFault = 0U;
    testCase->expectedAction = PROTECTION_ACTION_NONE;
    testCase->input = safeInput;

    switch (caseIndex)
    {
    case 0U:
        break;

    case 1U:
        testCase->expectedFaultCode = Pile_UV_Warning;
        testCase->expectedAction = PROTECTION_ACTION_BLOCK_DCDC_START;
        testCase->input.dcdcVoltageIn = ProtectionSelfTest_MidFloat(PileVoltTHMin[1], PileVoltTHMin[0],
                                                                    PileVoltTHMin[0] - 0.1f);
        break;

    case 2U:
        testCase->expectedFaultCode = Pile_UV_Error;
        testCase->expectedAction = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
        testCase->input.dcdcVoltageIn = PileVoltTHMin[1] - 0.1f;
        break;

    case 3U:
        testCase->expectedFaultCode = Pile_OV_Warning;
        testCase->expectedAction = PROTECTION_ACTION_WARNING;
        testCase->input.dcdcVoltageIn = ProtectionSelfTest_MidFloat(PileVoltTHMax[0], PileVoltTHMax[1],
                                                                    PileVoltTHMax[0] + 0.1f);
        break;

    case 4U:
        testCase->expectedFaultCode = Pile_OV_Error;
        testCase->expectedAction = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
        testCase->input.dcdcVoltageIn = PileVoltTHMax[1] + 0.1f;
        break;

    case 5U:
        testCase->expectedFaultCode = Pile_OC_Error;
        testCase->expectedAction = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
        testCase->input.dcdcCurrentIn = PileCurrTHMax[1] + 0.1f;
        break;

    case 6U:
        testCase->expectedFaultCode = Pile_OT_Error;
        testCase->expectedAction = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
        testCase->input.pileTemperature = (int16_t)(PileTempTHMax[1] + 1);
        break;

    case 7U:
        testCase->expectedFaultCode = InH2_UP_Error;
        testCase->expectedAction = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
        testCase->input.inH2PressureValue = InH2PressureTHMin[1] - 0.1f;
        break;

    case 8U:
        testCase->expectedFaultCode = InH2_OP_Error;
        testCase->expectedAction = PROTECTION_ACTION_SHUTDOWN_SYSTEM;
        testCase->input.inH2PressureValue = InH2PressureTHMax[1] + 0.1f;
        break;

    case 9U:
        testCase->expectedDcdcFault = 12U;
        testCase->expectedAction = PROTECTION_ACTION_STOP_DCDC;
        testCase->input.internalDcdcFault = testCase->expectedDcdcFault;
        break;

    default:
        return 0U;
    }

    return 1U;
}

/* 控制板单板保护自测：只喂本地假输入，不改真实采样值，不控制硬件。 */
static void ProtectionSelfTest_RunStep(void)
{
    static uint8_t caseIndex = 0U;
    static uint32_t lastLogTick = 0U;
    ProtectionSelfTestCase testCase;
    ProtectionEvalResult result;
    uint8_t pass;
    uint32_t expectedPacked;
    uint32_t actualPacked;

    if ((HAL_GetTick() - lastLogTick) < PROTECTION_SELFTEST_LOG_INTERVAL_MS)
    {
        return;
    }
    lastLogTick = HAL_GetTick();

    if (ProtectionSelfTest_MakeCase(caseIndex, &testCase) == 0U)
    {
        caseIndex = 0U;
        (void)ProtectionSelfTest_MakeCase(caseIndex, &testCase);
    }

    result = ProtectionEval_EvaluateInput(&testCase.input);
    pass = ((result.faultCode == testCase.expectedFaultCode) &&
            (result.dcdcFaultCode == testCase.expectedDcdcFault) &&
            (result.action == testCase.expectedAction)) ? 1U : 0U;

    expectedPacked = ((uint32_t)testCase.expectedDcdcFault << 16) | (uint32_t)testCase.expectedFaultCode;
    actualPacked = ((uint32_t)result.dcdcFaultCode << 16) | (uint32_t)result.faultCode;

    SWO_LogEvent("PSELF",
                 (pass != 0U) ? "pass" : "fail",
                 (uint32_t)testCase.caseId,
                 expectedPacked,
                 actualPacked);
    if (pass == 0U)
    {
        SWO_LogEvent("PSELF",
                     "detail",
                     (uint32_t)testCase.expectedAction,
                     (uint32_t)result.action,
                     (uint32_t)result.source);
    }

    caseIndex++;
}
#endif

/* 更新新保护结果，并把新旧保护链差异写入环形 trace。 */
void ProtectionEval_UpdateTrace(void)
{
    ProtectionEvalResult newResult = {0U}; /* 新保护层本周期评估结果 */
    uint16_t oldFaultCode = System_ParaStructure.BugNumber; /* 旧保护链当前故障码 */
    uint16_t oldDcdcFault = (uint16_t)DCDC_Fault_num; /* 旧保护链 DCDC 故障码 */
    uint8_t oldSystemStatus = (uint8_t)BAT_realtimeInfo.systemStatus; /* 旧状态机当前状态 */
    uint16_t mismatchReason = PROTECTION_MISMATCH_NONE; /* 新旧保护链差异原因 */
    uint8_t index = gProtectionTraceIndex; /* 本次写入的环形缓冲下标 */
    uint8_t oldProtect = ProtectionEval_IsProtectStatus(oldSystemStatus); /* 旧状态机是否处于保护状态 */
    uint8_t runtimeProtectStatus = ProtectionEval_IsRuntimeProtectStatus(oldSystemStatus); /* 当前状态是否会调用旧保护链 */
    uint8_t compareValid = ((ProtectionEval_IsCompareValid() != 0U) && (runtimeProtectStatus != 0U)) ? 1U : 0U; /* 非运行/报警态不做保护影子评估 */
    static uint16_t lastLoggedOldFaultCode = 0xFFFFU; /* SWO 对比摘要用：避免每周期刷屏 */
    static uint16_t lastLoggedNewFaultCode = 0xFFFFU;
    static uint16_t lastLoggedOldDcdcFault = 0xFFFFU;
    static uint16_t lastLoggedNewDcdcFault = 0xFFFFU;
    static uint16_t lastLoggedMismatchReason = 0xFFFFU;
    static uint8_t lastLoggedAction = 0xFFU;
    static uint8_t lastLoggedSource = 0xFFU;
    static uint8_t lastLoggedCompareValid = 0xFFU;
    static uint16_t lastCountedMismatchReason = PROTECTION_MISMATCH_NONE;
    static uint32_t lastLogTick = 0U;

#if (PROTECTION_SOFTWARE_SELFTEST_ENABLE != 0U)
    ProtectionSelfTest_RunStep();
#endif

    if (compareValid != 0U)
    {
        /*
         * 旧保护链只在运行/报警态调用 Pile_Protect()。
         * 影子保护必须跟随相同状态边界，否则待机时会凭未建立的电堆电压/氢压生成伪故障。
         */
        newResult = ProtectionEval_EvaluateNow();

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
    }
    else
    {
        /* 未进入运行/报警态时，新保护层输出保持无故障，避免把启动条件不足当作保护故障。 */
        mismatchReason = PROTECTION_MISMATCH_NONE;
    }

    gProtectionCompareValid = compareValid;
    gProtectionCompareMismatchReason = mismatchReason;
    if ((mismatchReason != PROTECTION_MISMATCH_NONE) &&
        (mismatchReason != lastCountedMismatchReason))
    {
        gProtectionCompareMismatchCount++;
    }
    lastCountedMismatchReason = mismatchReason;

    gProtectionEvalResult.faultCode = newResult.faultCode;
    gProtectionEvalResult.dcdcFaultCode = newResult.dcdcFaultCode;
    gProtectionEvalResult.faultBitsLow = newResult.faultBitsLow;
    gProtectionEvalResult.faultBitsHigh = newResult.faultBitsHigh;
    gProtectionEvalResult.severity = newResult.severity;
    gProtectionEvalResult.source = newResult.source;
    gProtectionEvalResult.action = newResult.action;

    if (((HAL_GetTick() - lastLogTick) >= PROTECTION_COMPARE_LOG_MIN_INTERVAL_MS) &&
        ((mismatchReason != lastLoggedMismatchReason) ||
         (lastLoggedOldFaultCode != oldFaultCode) ||
         (lastLoggedNewFaultCode != newResult.faultCode) ||
         (lastLoggedOldDcdcFault != oldDcdcFault) ||
         (lastLoggedNewDcdcFault != newResult.dcdcFaultCode) ||
         (lastLoggedAction != newResult.action) ||
         (lastLoggedSource != newResult.source) ||
         (lastLoggedCompareValid != compareValid)))
    {
        uint32_t packedInfo = ((uint32_t)compareValid * 1000000UL) +
                              ((uint32_t)newResult.source * 10000UL) +
                              ((uint32_t)newResult.action * 100UL) +
                              (uint32_t)mismatchReason;

        SWO_LOG_PROT_COMPARE_EVENT("cmp",
                                   (uint32_t)oldFaultCode,
                                   (uint32_t)newResult.faultCode,
                                   packedInfo);
        lastLoggedOldFaultCode = oldFaultCode;
        lastLoggedNewFaultCode = newResult.faultCode;
        lastLoggedOldDcdcFault = oldDcdcFault;
        lastLoggedNewDcdcFault = newResult.dcdcFaultCode;
        lastLoggedMismatchReason = mismatchReason;
        lastLoggedAction = newResult.action;
        lastLoggedSource = newResult.source;
        lastLoggedCompareValid = compareValid;
        lastLogTick = HAL_GetTick();
    }

    /* 把本周期对比结果写入环形数组，现场没有日志时可直接用 Debug 查看。 */
    gProtectionTrace[index].tick = HAL_GetTick();
    gProtectionTrace[index].oldFaultCode = oldFaultCode;
    gProtectionTrace[index].newFaultCode = newResult.faultCode;
    gProtectionTrace[index].oldDcdcFault = oldDcdcFault;
    gProtectionTrace[index].newDcdcFault = newResult.dcdcFaultCode;
    gProtectionTrace[index].oldSystemStatus = oldSystemStatus;
    gProtectionTrace[index].oldProtect = oldProtect;
    gProtectionTrace[index].newAction = newResult.action;
    gProtectionTrace[index].compareValid = compareValid;
    gProtectionTrace[index].newSource = newResult.source;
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
    static uint8_t PileVoltTH = 0, PileCurrTH = 0, PileTempTH = 0, InH2PressureTH = 0; /* 各保护项连续触发计数和等级标志 */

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
        System_Start = SYS_START_CMD_NONE;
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

}
