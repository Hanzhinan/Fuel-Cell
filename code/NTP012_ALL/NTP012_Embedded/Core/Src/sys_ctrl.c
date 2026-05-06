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

BAT_realtimeInfo_TypeDef BAT_realtimeInfo;
BAT_baseInfo_TypeDef BAT_baseInfo;
IO_TypeDef GEN_CMD;
uint16_t HyCylinderCapacity;
uint8_t HyControl;

uint8_t DC_Mode = 0;

uint8_t sys_error = 0;

uint8_t sys_stopping_flag = 0;

// ?????????
uint32_t LoadPower;
float inH2Pressure, H2Pressure;
float FanSpeed;
System_ParaTypeDef System_ParaStructure;
Battery_ParaTypeDef Battery_ParaStructure;
int16_t DC_Temperature, Pile_Temperature;
uint8_t FanMinSpeed1, FanMinSpeed2, FanMinSpeed3;                                                       /* ���ȷֶ���Сռ�ձȲ��� */
float SpeedCurrent1, SpeedCurrent2, SpeedCurrent3;                                                      /* ���ȷֶε�����ֵ���� */
int16_t PileTargetTempterature;                                                                         /* ���Ŀ���¶Ȳ��� */
float DcDcStartVoltage;                                                                                 /* DCDC ��������ѹ��ֵ���� */
float CurrentIncrease;                                                                                  /* DCDC ����б�������������� */
float TargetVoltage;                                                                                    /* DCDC Ŀ�������ѹ���� */
float TargetCurrent, runCurrent;                                                                        /* DCDC Ŀ����������е������� */
Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num];                                                      /* ��ɨ������ */
int16_t DcTempTHMax[2], PileTempTHMax[2], PileTempTHMin, EvnTempTHMax[2], EvnTempTHMin;                 /* �¶ȱ�����ֵ���� */
uint8_t H2ContentTHMax[2];                                                                              /* ��Ũ�ȱ�����ֵ���� */
float PileCurrTHMax[2], PileVoltTHMax[2], PileVoltTHMin[2], H2PressureTHMin[2];                         /* ��ѵ�����ѹѹ����ֵ���� */
float InH2PressureTHMax[2], InH2PressureTHMin[2], LoadVoltTHMax[2], LoadVoltTHMin[2], LoadCurrTHMax[2]; /* ����͸�����ֵ���� */
uint8_t constVol1, constPower1, constVol2, constPower2;                                                 /* �㹦�ʲ����ֶβ��� */
uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW;                                /* �������ز��� */
uint8_t System_Start = 0;                                                                               /* ϵͳ��ͣ����״̬ */
float TestTargetVoltage;                                                                                /* ����ģʽĿ���ѹ */
float TestTargetCurrent;                                                                                /* ����ģʽĿ����� */
IO_TypeDef IO_TypeStructure;                                                                            /* ����ģʽ IO ������ */
uint8_t TestFanSpeed = 0, TestBlowInterval = 0, TestBlowTime = 0;                                       /* ����ģʽ���Ⱥʹ�ɨ���� */
uint16_t TestPulseInterval = 0, TestPulseTime = 0;                                                      /* ����ģʽ������� */
uint8_t pulse_test_flag = 0;                                                                            /* ����ģʽ�������ʹ�ܱ�־ */
uint8_t StandbyFlag = 0, StandbyCNT = 0;                                                                /* �������״̬ */
uint16_t motor_vol = 0, motor_cur = 0;                                                                  /* ���ص�ѹ���� */
uint8_t ui_stack_temp_sensor_ok = 0U;
uint8_t ui_in_h2_pressure_sensor_ok = 0U;
uint8_t ui_env_temp_sensor_ok = 0U;
uint8_t ui_bottle_h2_pressure_sensor_ok = 0U;
uint8_t ui_blow_complete = 0U;
uint8_t ui_dcdc_input_voltage_ok = 0U;
uint8_t ui_dcdc_start_allowed = 0U;
uint16_t ui_sensor_self_check_bits = 0U;
uint16_t ui_start_condition_bits = 0U;
uint16_t ui_start_block_reason = UI_START_BLOCK_NONE;
uint16_t ui_reset_reason = UI_RESET_REASON_NONE;
static HydrogenControlState gHydrogenControlState;       /* ���/��ɨ����̬���棬��������ڷ���״̬�Ͷ�ʱ�� */
static TemperatureControlState gTemperatureControlState; /* �¿�״̬���棬���з��� PID ��ʷ�� */
static uint16_t gUiStartBlockReasonLatched = UI_START_BLOCK_NONE;

static uint8_t UiIsTemperatureValid(int16_t temperature)
{
    return ((temperature > -40) && (temperature < 150)) ? 1U : 0U;
}

static uint8_t UiIsPressureSensorVoltageValid(float voltage)
{
    return ((voltage > PressureVol_L) && (voltage < PressureVol_H)) ? 1U : 0U;
}

static uint8_t UiIsInH2PressureReady(void)
{
    if (InH2PressProtSW == 0U)
    {
        return 1U;
    }

    return ((inH2Pressure < InH2PressureTHMax[0]) && (inH2Pressure > InH2PressureTHMin[0])) ? 1U : 0U;
}

static float UiSafeDivideFloat(float numerator, float denominator)
{
    if ((denominator < 0.0001f) && (denominator > -0.0001f))
    {
        return 0.0f;
    }

    return numerator / denominator;
}

static void UiRefreshStartInterface(uint8_t dcStartVolCnt)
{
    uint16_t conditionBits = 0U;
    uint16_t blockReason = UI_START_BLOCK_NONE;
    uint8_t intakeValveOk = 0U;
    uint8_t exhaustValveOk = 0U;
    uint8_t inH2PressureOk = 0U;
    float inH2SensorVoltage = 0.0f;
    float bottleH2SensorVoltage = 0.0f;

    inH2SensorVoltage = Get_SC_Voltage(SC_Press_H2);
    bottleH2SensorVoltage = Get_SC_Voltage(SC_Press_H2bottle);

    ui_stack_temp_sensor_ok = UiIsTemperatureValid(Pile_Temperature);
    ui_in_h2_pressure_sensor_ok = UiIsPressureSensorVoltageValid(inH2SensorVoltage);
    ui_env_temp_sensor_ok = UiIsTemperatureValid(System_ParaStructure.ENVtemperature);
    ui_bottle_h2_pressure_sensor_ok = UiIsPressureSensorVoltageValid(bottleH2SensorVoltage);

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

    ui_dcdc_input_voltage_ok = (DCDC_Voltage_IN > 12.0f) ? 1U : 0U;
    ui_blow_complete = (dcStartVolCnt != 0U) ? 1U : 0U;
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

    ui_dcdc_start_allowed = ((ui_blow_complete != 0U) && (ui_dcdc_input_voltage_ok != 0U)) ? 1U : 0U;
    if (ui_dcdc_start_allowed != 0U)
    {
        conditionBits |= UI_START_CONDITION_DCDC_START_ALLOWED;
    }
    ui_start_condition_bits = conditionBits;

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
/* ����ϵͳ tick ��ֵ�������� 32 λ�������ơ� */
static uint32_t safe_time_diff(uint32_t current, uint32_t previous)
{
    return (current >= previous) ? (current - previous) : (UINT32_MAX - previous + current + 1U);
}

uint8_t pulse_state = 0;
;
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

void Test_pulse_control_process(void)
{

    static uint32_t last_switch_time = 0;
    static uint8_t first_run = 1;
    uint32_t current_time = HAL_GetTick();

    if (first_run)
    {
        // ?????????????????��????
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

float lastCurrrnt = 0;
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

void DcClose(void)
{
    DCDC_Control(0, TargetVoltage, 0);
    lastCurrrnt = 0;
}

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

ErrorStatus delay_ms(uint32_t ms)
{
    static uint32_t delay_start_time = 0;
    static uint8_t in_delay = 0;
    uint32_t current_time = HAL_GetTick();

    if (!in_delay)
    {
        // ????��????
        delay_start_time = current_time;
        in_delay = 1;
        return ERROR; // ????????????��???
    }

    uint32_t elapsed_time = safe_time_diff(current_time, delay_start_time);

    if (elapsed_time >= ms)
    {
        in_delay = 0; // ????????????????????
        return SUCCESS;
    }
    else
    {
        return ERROR;
    }
}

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

static void ProtectEnterLP(void)
{
    //	__HAL_RCC_PWR_CLK_ENABLE();
    //	HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN1);
    //	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
    //	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
    //	HAL_PWR_EnterSTANDBYMode();
}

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

void TIM1_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
{
    __HAL_RCC_TIM1_CLK_DISABLE();
    /* USER CODE BEGIN TIM1_MspDeInit 1 */
    /* TIM1 interrupt Deinit */
    HAL_NVIC_DisableIRQ(TIM1_BRK_TIM9_IRQn);
    HAL_GPIO_DeInit(GPIOE, GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14);
}

void gpio_reset(void)
{
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOC, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOD, GPIO_PIN_All);
    HAL_GPIO_DeInit(GPIOE, GPIO_PIN_All);
}

uint8_t PileStableFlag = 0;
uint32_t PileStartupTime = 0;
static uint8_t dcdc_start = 0;
static uint8_t dcdc_start_haha = 0;
void System_StatusSW(void)
{
    static uint8_t BlowTimeFlag = 0, DCTimeFlag = 0, DcStartVolCnt = 0, TestBlowTimeFlag = 0, SampleTimeFlag = 0,
                   shutdownCNT = 0, DcClose = 0, AlarmCnt = 0, AlarmTimeFlag = 0, TempTimeFlag = 0;
    static uint16_t cnt = 0;
    ErrorStatus self_Status;

    DiagnosticSyncStatus();
    StandbyCheck();
    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_STANDBY:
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
        TemperatureControlInit(&gTemperatureControlState);
        HSD_H2in_ctrl_ENABLE;
        PWM_SETState(PWM_FAN_ctrl1, 25000, 30, 1);
		
		  if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            if (HydrogenControlStartBlow(&gHydrogenControlState) != ERROR)
						{
							BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
							if(dcdc_start ==0){
							
							}
							
						}
                
        }
//        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
//        {
//            if ((DcStartVolCnt == 0U) && (HydrogenControlStartBlow(&gHydrogenControlState) != ERROR))
//            {
//                DcStartVolCnt = 1U;
//            }
//            else
//            {
//                if (DCDC_Voltage_IN > 12.0f)
//                {
//                    DcStartVolCnt++;
//                    if (DcStartVolCnt >= 21U)
//                    {
////                        DCDC_Start();
//                        BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
//                        DcStartVolCnt = 0U;
//                    }
//                }
//                else
//                {
//                    DcStartVolCnt = 1U;
//                }
//            }
//         }
        break;

    case SYSTEM_RUNNING:
			
				if(DCDC_Voltage_IN < 18U){
				
				}else{
						dcdc_start = 1;
				}
					if(dcdc_start == 1){
						DCDC_Start();	
					dcdc_start= 0;								 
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
    }

    UiRefreshStartInterface(DcStartVolCnt);
    DiagnosticSyncStatus();
}

void Init_BAT_Info(void)
{
    memset(&BAT_baseInfo, 0, sizeof(BAT_baseInfo_TypeDef));
    memset(&BAT_realtimeInfo, 0, sizeof(BAT_realtimeInfo_TypeDef));
    HydrogenControlInit(&gHydrogenControlState);
    DiagnosticInit();
}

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
 * @brief ?????????��??
 * @note  ?? while(1) ????��????????????��???????????????
 */
void DCDC_Error_Monitor_Task(System_Interface_t *interface)
{
    static DCDC_Error_t reported_error = DCDC_OK;

    // 1. ?????�?????��???????????????? CPU
    if (interface->error_code == reported_error)
    {
        return;
    }

    reported_error = interface->error_code;

    // 3. ??��????????????��????????? switch
    if (reported_error != DCDC_OK)
    {
        // ??????????????��??????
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
        // ?????????????????��????????????
    }
}
