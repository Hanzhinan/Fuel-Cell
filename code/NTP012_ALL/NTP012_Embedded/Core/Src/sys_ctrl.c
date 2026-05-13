#include "sys_ctrl.h"

#include <math.h>
#include <string.h>
#include "user.h"
#include "dcConfig.h"
#include "adc.h"
#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_prot.h"
#include "tim.h"
#include "usart.h"
#include "flash_helper.h"
#include "ModbusRTU_handle.h"
#include "System_Data.h"
#include "control_diagnostic.h"
#include "hydrogen_control.h"
#include "temperature_control.h"

BAT_realtimeInfo_TypeDef BAT_realtimeInfo; /* 系统实时信息缓存，供通信和 UI 读取 */
BAT_baseInfo_TypeDef BAT_baseInfo; /* 设备基础信息缓存，供通信和 UI 读取 */
IO_TypeDef GEN_CMD; /* 通用控制命令缓存 */
uint16_t HyCylinderCapacity; /* 氢瓶容量参数 */
uint8_t HyControl; /* 氢系统控制标志 */

uint8_t DC_Mode = 0; /* DCDC 工作模式 */

uint8_t sys_error = 0; /* 系统错误标志，0=无错误 */

uint8_t sys_stopping_flag = 0; /* 系统关机流程标志 */

// 系统运行参数
uint32_t LoadPower; /* 负载功率 */
float inH2Pressure, H2Pressure; /* 进氢压力、氢瓶压力 */
float FanSpeed; /* 风扇转速反馈 */
System_ParaTypeDef System_ParaStructure; /* 系统参数缓存 */
Battery_ParaTypeDef Battery_ParaStructure; /* 电池参数缓存 */
int16_t DC_Temperature, Pile_Temperature; /* DCDC 温度、电堆温度 */
uint8_t FanMinSpeed1, FanMinSpeed2, FanMinSpeed3;                                                       /* 风扇分段最小占空比参数 */
float SpeedCurrent1, SpeedCurrent2, SpeedCurrent3;                                                      /* 风扇分段电流阈值参数 */
int16_t PileTargetTempterature;                                                                         /* 电堆目标温度参数 */
float DcDcStartVoltage;                                                                                 /* DCDC 启动输入电压阈值参数 */
float CurrentIncrease;                                                                                  /* DCDC 电流爬升斜率参数 */
float TargetVoltage;                                                                                    /* DCDC 目标电压参数 */
float TargetCurrent, runCurrent;                                                                        /* DCDC 目标电流和运行电流参数 */
Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num];                                                      /* 吹扫参数 */
int16_t DcTempTHMax[2], PileTempTHMax[2], PileTempTHMin, EvnTempTHMax[2], EvnTempTHMin;                 /* 温度保护阈值参数 */
uint8_t H2ContentTHMax[2];                                                                              /* 氢浓度保护阈值参数 */
float PileCurrTHMax[2], PileVoltTHMax[2], PileVoltTHMin[2], H2PressureTHMin[2];                         /* 电堆电流、电堆电压、氢瓶压力阈值参数 */
float InH2PressureTHMax[2], InH2PressureTHMin[2], LoadVoltTHMax[2], LoadVoltTHMin[2], LoadCurrTHMax[2]; /* 进氢压力和负载阈值参数 */
uint8_t constVol1, constPower1, constVol2, constPower2;                                                 /* 恒功率分段参数 */
uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW;                                /* 保护开关参数 */
uint8_t System_Start = 0;                                                                               /* 系统启停控制状态 */
float TestTargetVoltage;                                                                                /* 测试模式目标电压 */
float TestTargetCurrent;                                                                                /* 测试模式目标电流 */
IO_TypeDef IO_TypeStructure;                                                                            /* 测试模式 IO 控制字 */
uint8_t TestFanSpeed = 0, TestBlowInterval = 0, TestBlowTime = 0;                                       /* 测试模式风扇和吹扫参数 */
uint16_t TestPulseInterval = 0, TestPulseTime = 0;                                                      /* 测试模式脉冲参数 */
uint8_t pulse_test_flag = 0;                                                                            /* 测试模式脉冲使能标志 */
uint8_t StandbyFlag = 0, StandbyCNT = 0;                                                                /* 待机状态 */
uint16_t motor_vol = 0, motor_cur = 0;                                                                  /* 负载电压电流 */
uint8_t ui_stack_temp_sensor_ok = 0U; /* UI 字段：电堆温度传感器自检结果 */
uint8_t ui_in_h2_pressure_sensor_ok = 0U; /* UI 字段：进氢压力传感器自检结果 */
uint8_t ui_env_temp_sensor_ok = 0U; /* UI 字段：环境温度传感器自检结果 */
uint8_t ui_bottle_h2_pressure_sensor_ok = 0U; /* UI 字段：氢瓶压力传感器自检结果 */
uint8_t ui_blow_complete = 0U; /* UI 字段：吹扫完成标志 */
uint8_t ui_dcdc_input_voltage_ok = 0U; /* UI 字段：DCDC 输入电压满足启动条件 */
uint8_t ui_dcdc_start_allowed = 0U; /* UI 字段：DCDC 允许启动 */
uint16_t ui_sensor_self_check_bits = 0U; /* UI 字段：传感器自检 bitmask */
uint16_t ui_start_condition_bits = 0U; /* UI 字段：启动条件 bitmask */
uint16_t ui_start_block_reason = UI_START_BLOCK_NONE; /* UI 字段：当前启动阻塞原因 */
uint16_t ui_reset_reason = UI_RESET_REASON_NONE; /* UI 字段：复位/关机来源 */
static HydrogenControlState gHydrogenControlState;       /* 氢气和吹扫控制状态缓存，用于阀状态和定时控制 */
static TemperatureControlState gTemperatureControlState; /* 温控状态缓存，用于风扇 PID 历史量 */
static uint16_t gUiStartBlockReasonLatched = UI_START_BLOCK_NONE; /* 启动失败原因锁存，避免状态跳转后原因丢失 */

/* 判断温度采样值是否处于传感器有效范围。 */
static uint8_t UiIsTemperatureValid(int16_t temperature)
{
    return ((temperature > -40) && (temperature < 150)) ? 1U : 0U;
}

/* 判断压力传感器原始电压是否处于有效范围。 */
static uint8_t UiIsPressureSensorVoltageValid(float voltage)
{
    return ((voltage > PressureVol_L) && (voltage < PressureVol_H)) ? 1U : 0U;
}

/* 判断进氢压力是否满足启动条件；保护开关关闭时直接认为满足。 */
static uint8_t UiIsInH2PressureReady(void)
{
    if (InH2PressProtSW == 0U)
    {
        return 1U;
    }

    return ((inH2Pressure < InH2PressureTHMax[0]) && (inH2Pressure > InH2PressureTHMin[0])) ? 1U : 0U;
}

/* 浮点安全除法，分母接近 0 时返回 0，避免异常结果。 */
static float UiSafeDivideFloat(float numerator, float denominator)
{
    if ((denominator < 0.0001f) && (denominator > -0.0001f))
    {
        return 0.0f;
    }

    return numerator / denominator;
}

/* 刷新 UI 启动条件、自检 bitmask 和启动阻塞原因。 */
static void UiRefreshStartInterface(uint8_t dcStartVolCnt)
{
    uint16_t conditionBits = 0U; /* 启动条件 bitmask 临时值 */
    uint16_t blockReason = UI_START_BLOCK_NONE; /* 启动阻塞原因临时值 */
    uint8_t intakeValveOk = 0U; /* 进氢阀就绪状态 */
    uint8_t exhaustValveOk = 0U; /* 排气阀就绪状态 */
    uint8_t inH2PressureOk = 0U; /* 进氢压力就绪状态 */
    float inH2SensorVoltage = 0.0f; /* 进氢压力传感器原始电压 */
    float bottleH2SensorVoltage = 0.0f; /* 氢瓶压力传感器原始电压 */

    /* 读取压力传感器原始电压，用于自检有效性判断。 */
    inH2SensorVoltage = Get_SC_Voltage(SC_Press_H2);
    bottleH2SensorVoltage = Get_SC_Voltage(SC_Press_H2bottle);

    ui_stack_temp_sensor_ok = UiIsTemperatureValid(Pile_Temperature);
    ui_in_h2_pressure_sensor_ok = UiIsPressureSensorVoltageValid(inH2SensorVoltage);
    ui_env_temp_sensor_ok = UiIsTemperatureValid(System_ParaStructure.ENVtemperature);
    ui_bottle_h2_pressure_sensor_ok = UiIsPressureSensorVoltageValid(bottleH2SensorVoltage);

    /* 重新组装传感器自检 bitmask，供 UI 一次读取。 */
    ui_sensor_self_check_bits = 0U;
    if (ui_stack_temp_sensor_ok != 0U)
    {
        ui_sensor_self_check_bits |= UI_SENSOR_SELF_CHECK_STACK_TEMP_OK;
    }
    if (ui_in_h2_pressure_sensor_ok != 0U)
    {
        ui_sensor_self_check_bits |= UI_SENSOR_SELF_CHECK_IN_H2_PRESSURE_OK;
    }
    if (ui_env_temp_sensor_ok != 0U)
    {
        ui_sensor_self_check_bits |= UI_SENSOR_SELF_CHECK_ENV_TEMP_OK;
    }
    if (ui_bottle_h2_pressure_sensor_ok != 0U)
    {
        ui_sensor_self_check_bits |= UI_SENSOR_SELF_CHECK_BOTTLE_H2_PRESSURE_OK;
    }

#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
    /* 电源单测 DCDC 时没有真实吹扫流程，UI 启动条件按输入电压稳定判断。 */
    ui_dcdc_input_voltage_ok = (DCDC_Voltage_IN >= DCDC_POWER_SUPPLY_START_VOLTAGE_V) ? 1U : 0U;
    ui_blow_complete = 1U;
#else
    /* 正常电堆模式下，启动条件仍沿用电堆电压和吹扫计数。 */
    ui_dcdc_input_voltage_ok = (DCDC_Voltage_IN > 12.0f) ? 1U : 0U;
    ui_blow_complete = (dcStartVolCnt != 0U) ? 1U : 0U;
#endif
    intakeValveOk = (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_5) == GPIO_PIN_SET) ? 1U : 0U;
    exhaustValveOk = (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_6) == GPIO_PIN_SET) ? 1U : 0U;
    inH2PressureOk = UiIsInH2PressureReady();

    if (ui_dcdc_input_voltage_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_STACK_VOLTAGE_OK;
    }
    if (inH2PressureOk != 0U)
    {
        conditionBits |= UI_START_CONDITION_IN_H2_PRESSURE_OK;
    }
    if (ui_stack_temp_sensor_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_STACK_TEMP_SENSOR_OK;
    }
    if (ui_in_h2_pressure_sensor_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_IN_H2_PRESSURE_SENSOR_OK;
    }
    if (intakeValveOk != 0U)
    {
        conditionBits |= UI_START_CONDITION_INTAKE_VALVE_OK;
    }
    if (exhaustValveOk != 0U)
    {
        conditionBits |= UI_START_CONDITION_EXHAUST_VALVE_OK;
    }
    if (ui_blow_complete != 0U)
    {
        conditionBits |= UI_START_CONDITION_BLOW_COMPLETE;
    }
    if (ui_env_temp_sensor_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_ENV_TEMP_SENSOR_OK;
    }
    if (ui_bottle_h2_pressure_sensor_ok != 0U)
    {
        conditionBits |= UI_START_CONDITION_BOTTLE_H2_PRESSURE_SENSOR_OK;
    }

    /* DCDC 启动允许条件：吹扫完成且输入电压满足。 */
    ui_dcdc_start_allowed = ((ui_blow_complete != 0U) && (ui_dcdc_input_voltage_ok != 0U)) ? 1U : 0U;
    if (ui_dcdc_start_allowed != 0U)
    {
        conditionBits |= UI_START_CONDITION_DCDC_START_ALLOWED;
    }
    ui_start_condition_bits = conditionBits;

    /* 根据当前系统状态生成 UI 启动阻塞原因。 */
    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_SELF_TESTING:
        if (ui_stack_temp_sensor_ok == 0U)
        {
            blockReason = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
        }
        else if ((InH2PressProtSW != 0U) && (ui_in_h2_pressure_sensor_ok == 0U))
        {
            blockReason = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
        }
        else if ((EvnTempProtSW != 0U) && (ui_env_temp_sensor_ok == 0U))
        {
            blockReason = UI_START_BLOCK_ENV_TEMP_SENSOR_FAULT;
        }
        else if ((H2BotPrseeProtSW != 0U) && (ui_bottle_h2_pressure_sensor_ok == 0U))
        {
            blockReason = UI_START_BLOCK_BOTTLE_H2_PRESSURE_SENSOR_FAULT;
        }
        break;
    case SYSTEM_STARTING:
        if (ui_stack_temp_sensor_ok == 0U)
        {
            blockReason = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
        }
        else if (ui_in_h2_pressure_sensor_ok == 0U)
        {
            blockReason = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
        }
        else if (inH2PressureOk == 0U)
        {
            blockReason = UI_START_BLOCK_IN_H2_PRESSURE_LOW;
        }
        else if (intakeValveOk == 0U)
        {
            blockReason = UI_START_BLOCK_VALVE_STATE_NOT_READY;
        }
        else if (ui_blow_complete == 0U)
        {
            blockReason = UI_START_BLOCK_BLOW_NOT_COMPLETE;
        }
        else if (ui_dcdc_input_voltage_ok == 0U)
        {
            blockReason = UI_START_BLOCK_STACK_VOLTAGE_LOW;
        }
        else if (ui_dcdc_start_allowed == 0U)
        {
            blockReason = UI_START_BLOCK_DCDC_NOT_ALLOWED;
        }
        break;
    case SYSTEM_STARTUP_FAILURE:
        if (gUiStartBlockReasonLatched != UI_START_BLOCK_NONE)
        {
            blockReason = gUiStartBlockReasonLatched;
        }
        else
        {
            blockReason = UI_START_BLOCK_STARTUP_FAILURE_LATCHED;
        }
        break;
    default:
        blockReason = UI_START_BLOCK_NONE;
        break;
    }

    if ((blockReason != UI_START_BLOCK_NONE) &&
        ((BAT_realtimeInfo.systemStatus == SYSTEM_SELF_TESTING) || (BAT_realtimeInfo.systemStatus == SYSTEM_STARTING)))
    {
        gUiStartBlockReasonLatched = blockReason;
    }

    ui_start_block_reason = blockReason;
}
/* 计算系统 tick 差值，兼容 32 位计数回绕 */
/* 计算系统 tick 差值，兼容 32 位计数回绕。 */
static uint32_t safe_time_diff(uint32_t current, uint32_t previous)
{
    return (current >= previous) ? (current - previous) : (UINT32_MAX - previous + current + 1U);
}

uint8_t pulse_state = 0; /* 测试脉冲当前输出状态 */
;
/* 设置测试脉冲 GPIO 输出状态，并同步 pulse_state。 */
void set_pulse_state(uint8_t state)
{
    if (state)
    {
        HAL_GPIO_WritePin(GPIOE, GPIO_PIN_10, GPIO_PIN_SET);
    }
    else
    {
        HAL_GPIO_WritePin(GPIOE, GPIO_PIN_10, GPIO_PIN_RESET);
    }
    pulse_state = state;
}

/* 测试模式脉冲控制任务，根据 on/off 时间翻转输出。 */
void Test_pulse_control_process(void)
{

    static uint32_t last_switch_time = 0;
    static uint8_t first_run = 1;
    uint32_t current_time = HAL_GetTick();

    if (first_run)
    {
        // 首次运行先关闭脉冲输出
        set_pulse_state(0);
        last_switch_time = current_time;
        first_run = 0;
        return;
    }

    CycleParams params;
    params.off_time = TestPulseInterval;
    params.on_time = TestPulseTime;
    uint32_t required_duration = pulse_state ? params.on_time : params.off_time;
    uint32_t elapsed_time = safe_time_diff(current_time, last_switch_time);

    if (elapsed_time >= required_duration)
    {
        set_pulse_state(!pulse_state);
        last_switch_time = current_time;
    }
}

float lastCurrrnt = 0; /* DCDC 缓升/缓降过程中的上一次电流值 */
/* DCDC 电流缓升控制，按 CurrentIncrease 逐步增加到目标电流。 */
void CurrentInc(float current, float voltage)
{
    lastCurrrnt += CurrentIncrease * 0.1f;
    if (lastCurrrnt < current)
    {
        DCDC_Control(lastCurrrnt, voltage, 1);
    }
    else
    {
        lastCurrrnt = current;
        DCDC_Control(current, voltage, 1);
    }
}

/* DCDC 关闭辅助函数，输出电流降为 0 并清空历史电流。 */
void DcClose(void)
{
    DCDC_Control(0, TargetVoltage, 0);
    lastCurrrnt = 0;
}

/* DCDC 电流缓降控制，电流降到安全值后返回 1。 */
uint8_t CurrentDec(float voltage)
{
    float tempCurrrnt = 0;

    if (DCDC_Current_IN > 5)
    {
        tempCurrrnt = DCDC_Current_IN - 5;
        DCDC_Control(tempCurrrnt, voltage, 1);
        (void)tempCurrrnt; // FIXEME
        return 0;
    }
    else
    {
        DCDC_Control(0, voltage, 0);
        lastCurrrnt = 0;
        return 1;
    }
}

/* 报警状态下降流控制，将运行电流逐步降到限制值。 */
void AlarmCurrentDec(float current, float voltage)
{
    lastCurrrnt -= CurrentIncrease * 0.1f;
    if (lastCurrrnt > current)
    {
        DCDC_Control(lastCurrrnt, voltage, 1);
    }
    else
    {
        lastCurrrnt = current;
        DCDC_Control(current, voltage, 1);
    }
}

/* 压力采样换算函数，将 ADC 电压换算为压力值。 */
float PressureSamp(uint8_t channel)
{
    float temp;
    temp = Get_SC_Voltage(channel);
    if (temp < 0)
        temp = 0;
    //	temp = (temp * 20 + 1.428f) * 4.374453f;
    temp = 0.10072f * temp + 18.75f;
    return temp;
}

/* 非阻塞延时函数，多次调用后达到指定时间才返回 SUCCESS。 */
ErrorStatus delay_ms(uint32_t ms)
{
    static uint32_t delay_start_time = 0;
    static uint8_t in_delay = 0;
    uint32_t current_time = HAL_GetTick();

    if (!in_delay)
    {
        // 首次进入延时，记录起始时间
        delay_start_time = current_time;
        in_delay = 1;
        return ERROR; // 延时尚未完成
    }

    uint32_t elapsed_time = safe_time_diff(current_time, delay_start_time);

    if (elapsed_time >= ms)
    {
        in_delay = 0; // 延时完成后复位状态
        return SUCCESS;
    }
    else
    {
        return ERROR;
    }
}

/* 待机计数检查，长时间待机后置位 StandbyFlag。 */
static void StandbyCheck(void)
{
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_RESET)
    {
        StandbyCNT++;
    }
    else
    {
        StandbyCNT = 0;
    }
    if (StandbyCNT >= 200)
    {
        StandbyCNT = 0;
        StandbyFlag = 1;
    }
}

/* 进入低功耗前的旧处理入口，当前主要保留标志清零。 */
static void EnterLP(void)
{
    if (StandbyFlag == 1)
    {
        StandbyFlag = 0;
        //		__HAL_RCC_PWR_CLK_ENABLE();
        //		HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN1);
        //		__HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
        //		__HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
        //		HAL_PWR_EnterSTANDBYMode();
    }
}

/* 保护关机后的低功耗入口，当前保留复位/休眠注释逻辑。 */
static void ProtectEnterLP(void)
{
    //	__HAL_RCC_PWR_CLK_ENABLE();
    //	HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN1);
    //	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
    //	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
    //	HAL_PWR_EnterSTANDBYMode();
}

/* 测试脉冲使用的 TIM1 GPIO 复用初始化。 */
void TIM1_Base_MspInit(TIM_HandleTypeDef *tim_baseHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    /* TIM1 clock enable */
    __HAL_RCC_TIM1_CLK_ENABLE();

    __HAL_RCC_GPIOE_CLK_ENABLE();
    /**TIM1 GPIO Configuration
    PE15     ------> TIM1_BKIN
    */
    GPIO_InitStruct.Pin = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF1_TIM1;
    HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

    /* TIM1 interrupt Init */
    HAL_NVIC_SetPriority(TIM1_BRK_TIM9_IRQn, 0, 1);
    HAL_NVIC_EnableIRQ(TIM1_BRK_TIM9_IRQn);
}

/* 释放 TIM1 和相关 GPIO 复用配置。 */
void TIM1_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
{
    __HAL_RCC_TIM1_CLK_DISABLE();
    /* USER CODE BEGIN TIM1_MspDeInit 1 */
    /* TIM1 interrupt Deinit */
    HAL_NVIC_DisableIRQ(TIM1_BRK_TIM9_IRQn);
    HAL_GPIO_DeInit(GPIOE, GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14);
}

/* 将主要 GPIO 端口反初始化，供低功耗/保护流程使用。 */
void gpio_reset(void)
{
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOC, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOD, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOE, GPIO_PIN_All);
}

uint8_t PileStableFlag = 0; /* 电堆稳定标志，旧逻辑保留 */
uint32_t PileStartupTime = 0; /* 电堆启动计时，旧逻辑保留 */
static uint8_t dcdc_start = 0; /* DCDC 待启动标志 */
static uint8_t dcdc_start_haha = 0; /* 旧调试变量，当前未参与控制 */
/* 系统主状态机：处理启动、自检、运行、关机、报警和测试模式。 */
void System_StatusSW(void)
{
    static uint8_t BlowTimeFlag = 0, DCTimeFlag = 0, DcStartVolCnt = 0, TestBlowTimeFlag = 0, SampleTimeFlag = 0,
                   shutdownCNT = 0, DcClose = 0, AlarmCnt = 0, AlarmTimeFlag = 0, TempTimeFlag = 0; /* 状态机分时执行和计数变量 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE != 1U)
    static uint16_t cnt = 0;
#endif
    ErrorStatus self_Status; /* 自检函数返回状态 */

    /* 每个状态机周期先同步诊断快照，再检查待机超时。 */
    DiagnosticSyncStatus();
    StandbyCheck();
    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_STANDBY:
        /* 待机状态：等待开机命令，或执行待机低功耗。 */
        if (System_Start == 1)
        {
            BAT_realtimeInfo.systemStatus = SYSTEM_STARTING;
            gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;
            ui_start_block_reason = UI_START_BLOCK_NONE;
            ui_reset_reason = UI_RESET_REASON_NONE;
            System_Start = 0;
        }
        else if ((System_Start == 2) || (StandbyFlag == 1))
        {
            System_Start = 0;
            EnterLP();
        }
        break;

    case SYSTEM_SELF_TESTING:
        /* 自检状态：按配置检查温度、压力等传感器。 */
        self_Status = Pile_TempSensor_Check();
        if (self_Status == ERROR)
        {
            System_ParaStructure.BugNumber = Pile_TempSensor_Error;
            DiagnosticRecordEvent(kDiagnosticProtectSelfTestPileTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
            gUiStartBlockReasonLatched = UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT;
            ui_start_block_reason = gUiStartBlockReasonLatched;
            goto error;
        }

        if (InH2PressProtSW != 0U)
        {
            self_Status = InH2_PressSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = InH2_PressSensor_Error;
                DiagnosticRecordEvent(kDiagnosticProtectSelfTestInH2Press, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
                gUiStartBlockReasonLatched = UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT;
                ui_start_block_reason = gUiStartBlockReasonLatched;
                goto error;
            }
        }

        H2BotPrseeProtSW = 0;
        if (H2BotPrseeProtSW != 0U)
        {
            self_Status = H2_PressSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = H2_PressSensor_Error;
                DiagnosticRecordEvent(kDiagnosticProtectSelfTestBottleH2Press, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
                gUiStartBlockReasonLatched = UI_START_BLOCK_BOTTLE_H2_PRESSURE_SENSOR_FAULT;
                ui_start_block_reason = gUiStartBlockReasonLatched;
                goto error;
            }
        }

        EvnTempProtSW = 0;
        if (EvnTempProtSW != 0U)
        {
            self_Status = Evn_TempSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = Evn_TempSensor_Error;
                DiagnosticRecordEvent(kDiagnosticProtectSelfTestEnvTemp, kDiagnosticSeverityError, System_ParaStructure.BugNumber);
                gUiStartBlockReasonLatched = UI_START_BLOCK_ENV_TEMP_SENSOR_FAULT;
                ui_start_block_reason = gUiStartBlockReasonLatched;
                goto error;
            }
        }

        if (delay_ms(2000) == SUCCESS)
        {
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        }
        break;

error:
        ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
        BAT_realtimeInfo.systemStatus = SYSTEM_STARTUP_FAILURE;
        break;

    case SYSTEM_STARTING:
        /* 启动状态：初始化温控，正常模式执行进氢吹扫，电源单测模式跳过氢气流程。 */
        TemperatureControlInit(&gTemperatureControlState);
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        HSD_H2in_ctrl_DISABLE;
        HSD_H2out_ctrl_DISABLE;
        PWM_SETState(PWM_FAN_ctrl1, 25000, 30, 1);
        dcdc_start = 1U;
        DcStartVolCnt = 0U;
        BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
#else
        HSD_H2in_ctrl_ENABLE;
        PWM_SETState(PWM_FAN_ctrl1, 25000, 30, 1);

        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            if (HydrogenControlStartBlow(&gHydrogenControlState) != ERROR)
            {
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
            }
        }
#endif
        break;

    case SYSTEM_RUNNING:
        /* 运行状态：正常模式执行氢气、保护、温控和 DCDC 控制；电源单测模式只保留 DCDC/温控必要逻辑。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        if (dcdc_start == 1U)
        {
            /* 输入电压连续达到阈值后才允许启动 DCDC，避免电源/电堆刚建立电压时误启动。 */
            if (DCDC_Voltage_IN >= DCDC_POWER_SUPPLY_START_VOLTAGE_V)
            {
                if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
                {
                    if (DcStartVolCnt < DCDC_POWER_SUPPLY_START_STABLE_TICKS)
                    {
                        DcStartVolCnt++;
                    }

                    if (DcStartVolCnt >= DCDC_POWER_SUPPLY_START_STABLE_TICKS)
                    {
                        DCDC_Start();
                        dcdc_start = 0U;
                        DcStartVolCnt = 0U;
                    }
                }
            }
            else
            {
                DcStartVolCnt = 0U;
            }
        }

        if (Time_JumpEdge(&TempTimeFlag, &time_1sec) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            (void)TemperatureControlStep(&gTemperatureControlState, temp_current);
        }

        if ((System_Start == 2U) || (StandbyFlag == 1U) || (DCDC_Fault_num != 0U))
#else
        if (DCDC_Voltage_IN < 18U)
        {
        }
        else
        {
            dcdc_start = 1;
        }
        if (dcdc_start == 1)
        {
            DCDC_Start();
            dcdc_start = 0;
        }

        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            HydrogenControlProcess(&gHydrogenControlState);
            Pile_Protect();
            DCDC_Protect();
        }
        if (Time_JumpEdge(&TempTimeFlag, &time_1sec) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            (void)TemperatureControlStep(&gTemperatureControlState, temp_current);
        }
        if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
        {
            if ((DcStartVolCnt >= 10U) && (sys_data.dcdc_ctrl != 0U))
            {
                runCurrent = (sys_data.dcdc_ctrl >> 8);
                TargetVoltage = (sys_data.dcdc_ctrl & 0xFF);
                if (cnt++ < 600U)
                {
                    DCDC_Control(runCurrent, TargetVoltage, 1);
                }
                else
                {
                    DCDC_Control(20, TargetVoltage, 1);
                    cnt = 0U;
                }
                DcClose = 0U;
            }
        }
        if ((System_Start == 2U) || (StandbyFlag == 1U) || (DCDC_Fault_num != 0U))
#endif
        {
            if (DCDC_Fault_num != 0U)
            {
                BAT_realtimeInfo.DcState = 1;
                BAT_realtimeInfo.DcErrFlag = DCDC_Fault_num;
                DiagnosticRecordEvent(kDiagnosticProtectDcdcFault, kDiagnosticSeverityError, DCDC_Fault_num);
                ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
                BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            }

            if ((StandbyFlag == 1U) && ((uint32_t)DCDC_Voltage_OUT >= constVol2))
            {
                BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            }
            System_Start = 0;
        }
        break;

    case SYSTEM_SHUTTING_DOWN:
        /* 关机状态：正常模式软降流并吹扫，电源单测模式直接停止 DCDC 和输出。 */
#if (DCDC_POWER_SUPPLY_TEST_ENABLE == 1U)
        DCDC_Stop();
        HSD_H2in_ctrl_DISABLE;
        HSD_H2out_ctrl_DISABLE;
        PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
        sys_stopping_flag = 0U;
        shutdownCNT = 0U;
        DcClose = 0U;
        DcStartVolCnt = 0U;
        System_Start = 0U;
        BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
        break;
#else
        if (System_Start == 3U)
        {
            DCDC_SoftStop();
            System_Start = 0;
        }

        if (Time_JumpEdge(&DCTimeFlag, &time_50ms) != 0)
        {
            if (((DcClose & 0x80U) == 0U) && (CurrentDec(TargetVoltage) != 0U))
            {
                DcClose |= 0x80U;
                BAT_realtimeInfo.Hy_TotalWh += BAT_realtimeInfo.Hy_CurrentWh;
                BAT_realtimeInfo.Hy_CurrentWh = 0;
                DcStartVolCnt = 0U;
            }
        }

        if ((DcClose & 0x80U) != 0U)
        {
            HSD_H2in_ctrl_DISABLE;
            PWM_SETState(PWM_FAN_ctrl1, 25000, 60, 1);
            if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
            {
                HydrogenControlShutBlow(&gHydrogenControlState);
                shutdownCNT++;
            }
            if ((Pile_Temperature <= 40) || (shutdownCNT >= 100U))
            {
                PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
                HSD_H2out_ctrl_DISABLE;
                sys_stopping_flag = 0;
                if (sys_error == 0U)
                {
                    BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
                }
                else
                {
                    ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
                    BAT_realtimeInfo.systemStatus = SYSTEM_PROTECT_SHUTDOWN;
                }
                shutdownCNT = 0U;
                DcClose = 0U;
            }
        }
        break;
#endif

    case SYSTEM_SHUTDOWN:
        if (delay_ms(3000) == SUCCESS)
        {
            DCDC_Stop();
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
            flash_helper_update();
        }
        break;

    case SYSTEM_PROTECT_SHUTDOWN:
        if (delay_ms(2000) == SUCCESS)
        {
            DCDC_Stop();
            flash_helper_update();
            if (StandbyFlag == 1U)
            {
                ProtectEnterLP();
            }
        }
        break;

    case SYSTEM_CRITICAL_SHUTDOWN:
        break;

    case SYSTEM_ALARM:
        if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
        {
            updateRunCurrent(motor_vol, motor_cur);
            AlarmCurrentDec(runCurrent * 0.5f, TargetVoltage);
        }
        if (Time_JumpEdge(&AlarmTimeFlag, &time_1sec) != 0)
        {
            if (System_ParaStructure.BugNumber == 0U)
            {
                AlarmCnt++;
            }
            else
            {
                AlarmCnt = 0U;
            }
            if (AlarmCnt >= 10U)
            {
                AlarmCnt = 0U;
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
            }
            Pile_Alarm();
            DCDC_Alarm();
        }
        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            HydrogenControlProcess(&gHydrogenControlState);
        }
        if (Time_JumpEdge(&TempTimeFlag, &time_50ms) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            (void)TemperatureControlStep(&gTemperatureControlState, temp_current);
            Pile_Protect();
            DCDC_Protect();
        }
        if (DCDC_Fault_num != 0U)
        {
            DiagnosticRecordEvent(kDiagnosticProtectDcdcFault, kDiagnosticSeverityError, DCDC_Fault_num);
            ui_reset_reason = UI_RESET_REASON_PROTECT_SHUTDOWN;
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        }
        break;

    case SYSTEM_STARTUP_FAILURE:
        ui_reset_reason = UI_RESET_REASON_STARTUP_FAILURE;
        ProtectEnterLP();
        break;

    case SYSTEM_TEST:
        if (IO_TypeStructure.bit.bit2 == 1U)
        {
            HSD_H2in_ctrl_ENABLE;
            DC_FAN_ENABLE;
        }
        else
        {
            HSD_H2in_ctrl_DISABLE;
            DC_FAN_DISABLE;
        }
        if (IO_TypeStructure.bit.bit3 == 1U)
        {
            PWM_SETState(PWM_FAN_ctrl1, 25000, TestFanSpeed, 1);
        }
        else
        {
            PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
        }
        if (IO_TypeStructure.bit.bit8 == 0U)
        {
            if (IO_TypeStructure.bit.bit4 == 1U)
            {
                HSD_H2out_ctrl_ENABLE;
            }
            else
            {
                HSD_H2out_ctrl_DISABLE;
            }
        }
        else
        {
            if (IO_TypeStructure.bit.bit9 == 1U)
            {
                if (Time_JumpEdge(&TestBlowTimeFlag, &time_100ms) != 0)
                {
                    HydrogenControlTestProcess(&gHydrogenControlState);
                }
            }
            else
            {
                HSD_H2out_ctrl_DISABLE;
            }
        }

        if (IO_TypeStructure.bit.bit5 == 1U)
        {
            HSD_heat_ctrl_ENABLE;
        }
        else
        {
            HSD_heat_ctrl_DISABLE;
        }
        if (IO_TypeStructure.bit.bit6 == 1U)
        {
            if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
            {
                CurrentInc(TestTargetCurrent, TestTargetVoltage);
            }
        }
        else
        {
            if (Time_JumpEdge(&DCTimeFlag, &time_50ms) != 0)
            {
                CurrentDec(TestTargetVoltage);
            }
        }
        if (IO_TypeStructure.bit.bit10 == 1U)
        {
            Test_pulse_control_process();
            if (pulse_test_flag == 0U)
            {
                Pulse_GPIO_Init();
                pulse_test_flag = 1U;
            }
        }
        else
        {
            if (pulse_test_flag == 1U)
            {
                pulse_test_flag = 0U;
                HAL_GPIO_WritePin(GPIOE, GPIO_PIN_10, GPIO_PIN_RESET);
                TIM1_Base_MspInit(&htim1);
            }
        }
        break;

    default:
        break;
    }

    /* 100ms 采样任务：刷新 UI/通信层所需实时量。 */
    if (Time_JumpEdge(&SampleTimeFlag, &time_100ms) != 0)
    {
        uint16_t temp = BAT_realtimeInfo.Hy_TotalWh + BAT_realtimeInfo.Hy_CurrentWh;
        if (temp > HyCylinderCapacity)
        {
            BAT_realtimeInfo.Hy_SOC = 0;
        }
        else if (HyCylinderCapacity == 0U)
        {
            BAT_realtimeInfo.Hy_SOC = 0;
        }
        else
        {
            BAT_realtimeInfo.Hy_SOC = (HyCylinderCapacity - temp) * 100 / HyCylinderCapacity;
        }
        Pile_Temperature = (int16_t)Get_SC_Temp(SC_FCtemp);
        DC_Temperature = (int16_t)Get_SC_Temp(SC_Press_H2leak);
        System_ParaStructure.ENVtemperature = (int16_t)Get_SC_Temp(SC_AMtemp);
        inH2Pressure = PressureSamp(SC_Press_H2);
        H2Pressure = PressureSamp(SC_Press_H2bottle);
        FanSpeed = Get_FAN_FG(FAN_FGcount1);
        BAT_realtimeInfo.OutVoltage = (uint16_t)(DCDC_Voltage_IN * 10);
        BAT_realtimeInfo.OutCurrent = (int16_t)(DCDC_Current_IN * 10);
        BAT_realtimeInfo.Temperature = Pile_Temperature;
        BAT_realtimeInfo.DcOutVoltage = (uint16_t)(DCDC_Voltage_OUT * 10);
        BAT_realtimeInfo.DcOutCurrent = (uint16_t)(DCDC_Current_OUT * 10);
        ProtectionEval_UpdateTrace();
    }

    UiRefreshStartInterface(DcStartVolCnt);
    DiagnosticSyncStatus();
}

/* 初始化实时信息、基础信息、氢气控制状态和诊断模块。 */
void Init_BAT_Info(void)
{
    memset(&BAT_baseInfo, 0, sizeof(BAT_baseInfo_TypeDef));
    memset(&BAT_realtimeInfo, 0, sizeof(BAT_realtimeInfo_TypeDef));
    HydrogenControlInit(&gHydrogenControlState);
    DiagnosticInit();
}

/* 初始化测试脉冲输出 GPIO。 */
void Pulse_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    TIM1_Base_MspDeInit(&htim1);
    __HAL_RCC_GPIOE_CLK_ENABLE();
    GPIO_InitStruct.Pin = GPIO_PIN_15;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);
}

/* 根据负载目标电压电流和 DCDC 输入电压计算运行电流。 */
void updateRunCurrent(uint16_t vol, uint16_t cur)
{
    float power = vol * cur * 0.01f;
    if (DCDC_Voltage_OUT <= constVol1)
    {
        runCurrent = UiSafeDivideFloat((power + constPower1 * 10), DCDC_Voltage_IN);
    }
    else if (DCDC_Voltage_OUT <= constVol2)
    {
        runCurrent = UiSafeDivideFloat((power + constPower2 * 10), DCDC_Voltage_IN);
    }
    else
    {
        runCurrent = UiSafeDivideFloat(power, DCDC_Voltage_IN);
    }
    if (runCurrent > TargetCurrent)
    {
        runCurrent = TargetCurrent;
    }
}

extern void SystemClock_STOPConfig(void);
extern TIM_HandleTypeDef htim6;
/* 进入休眠模式的旧接口，目前实际低功耗代码多为保留注释。 */
void EnterSleep(void)
{
    //	CAN_DISABLE;
    //	POWER12V_DISABLE;
    //	DCL_DISABLE;
    //	__HAL_RCC_TIM1_CLK_DISABLE();
    //	__HAL_RCC_TIM3_CLK_DISABLE();
    //	__HAL_RCC_TIM4_CLK_DISABLE();
    //	__HAL_RCC_TIM5_CLK_DISABLE();
    //	__HAL_RCC_TIM6_CLK_DISABLE();
    //	__HAL_RCC_ADC1_CLK_DISABLE();
    //	__HAL_RCC_ADC2_CLK_DISABLE();
    //	__HAL_RCC_CAN1_CLK_DISABLE();
    //	__HAL_RCC_CAN2_CLK_DISABLE();
    //	__HAL_RCC_GPIOB_CLK_DISABLE();
    //	__HAL_RCC_GPIOC_CLK_DISABLE();
    //	__HAL_RCC_GPIOD_CLK_DISABLE();
    //	__HAL_RCC_GPIOE_CLK_DISABLE();
    //	__HAL_RCC_GPIOH_CLK_DISABLE();
    //	__HAL_RCC_DMA2_CLK_DISABLE();
    //	HAL_NVIC_DisableIRQ(TIM1_BRK_TIM9_IRQn);
    //	HAL_NVIC_DisableIRQ(TIM4_IRQn);
    //	HAL_NVIC_DisableIRQ(TIM6_DAC_IRQn);
    //	HAL_NVIC_DisableIRQ(CAN1_RX0_IRQn);
    //	HAL_NVIC_DisableIRQ(CAN1_RX1_IRQn);
    //	HAL_NVIC_DisableIRQ(CAN2_RX0_IRQn);
    //	HAL_NVIC_DisableIRQ(CAN2_RX1_IRQn);
    //	HAL_NVIC_DisableIRQ(CAN2_RX1_IRQn);
    //	HAL_NVIC_DisableIRQ(CAN2_RX1_IRQn);
    //	HAL_NVIC_DisableIRQ(DMA2_Stream0_IRQn);
    //	HAL_NVIC_DisableIRQ(DMA2_Stream2_IRQn);
    //

    //	SystemClock_STOPConfig();
    //	MX_USART1_UART_Init();
    //	HAL_NVIC_SetPriority(USART1_IRQn, 0, 0);
    //    HAL_NVIC_EnableIRQ(USART1_IRQn);
    //	HAL_SuspendTick();
    //	HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON,PWR_SLEEPENTRY_WFI);
    //	HAL_ResumeTick();
    //	NVIC_SystemReset();
}

/**
 * @brief DCDC 错误监控任务
 * @note  在 while(1) 周期调用，只在错误码变化时处理。
 */
/* 监控 DCDC 内部错误码变化，并在故障时禁止使能命令。 */
void DCDC_Error_Monitor_Task(System_Interface_t *interface)
{
    static DCDC_Error_t reported_error = DCDC_OK;
    // 错误码未变化时直接返回，减少 CPU 开销
    if (interface->error_code == reported_error)
    {
        return;
    }

    reported_error = interface->error_code;
    // 错误码变化后再进入 switch
    if (reported_error != DCDC_OK)
    {
        // 出现故障时先禁止 DCDC 使能命令
        interface->enable_cmd = false;

        switch (reported_error)
        {
        case DCDC_ERR_OVER_I:
            break;

        case DCDC_ERR_OVER_V:
            break;

        case DCDC_ERR_INPUT_UNDER_V:
            break;

        default:
            break;
        }
    }
    else
    {
        // 首次运行先关闭脉冲输出????????
    }
}
