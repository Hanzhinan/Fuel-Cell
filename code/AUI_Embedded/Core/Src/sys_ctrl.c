#include "sys_ctrl.h"

#include <math.h>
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

BAT_realtimeInfo_TypeDef BAT_realtimeInfo;
BAT_baseInfo_TypeDef BAT_baseInfo;
IO_TypeDef GEN_CMD;
uint16_t HyCylinderCapacity;
uint8_t HyControl;

uint8_t DC_Mode = 0;

uint8_t sys_error = 0;

uint8_t sys_stopping_flag = 0;

// 状态显示参数
uint32_t LoadPower;
float inH2Pressure, H2Pressure;
float FanSpeed;
System_ParaTypeDef System_ParaStructure;
Battery_ParaTypeDef Battery_ParaStructure;
int16_t DC_Temperature, Pile_Temperature;

// 正常模式参数
uint8_t FanMinSpeed1, FanMinSpeed2, FanMinSpeed3;
float SpeedCurrent1, SpeedCurrent2, SpeedCurrent3;
int16_t PileTargetTempterature;
float DcDcStartVoltage;
float CurrentIncrease;
float TargetVoltage;
float TargetCurrent, runCurrent;
Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num];
int16_t DcTempTHMax[2], PileTempTHMax[2], PileTempTHMin, EvnTempTHMax[2], EvnTempTHMin;
uint8_t H2ContentTHMax[2];
float PileCurrTHMax[2], PileVoltTHMax[2], PileVoltTHMin[2], H2PressureTHMin[2];
float InH2PressureTHMax[2], InH2PressureTHMin[2], LoadVoltTHMax[2], LoadVoltTHMin[2], LoadCurrTHMax[2];
uint8_t constVol1, constPower1, constVol2, constPower2;
uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW;

// 测试模式参数
uint8_t System_Start = 0;
float TestTargetVoltage;
float TestTargetCurrent;
IO_TypeDef IO_TypeStructure;
uint8_t TestFanSpeed = 0, TestBlowInterval = 0, TestBlowTime = 0;
uint16_t TestPulseInterval = 0, TestPulseTime = 0;
uint8_t pulse_test_flag = 0;

// 温度pid
pid_p temp_pid;

// 当前GPIO状态 (0:关, 1:开)
uint8_t gpio_state = 0;

uint8_t StandbyFlag = 0, StandbyCNT = 0;
uint16_t motor_vol = 0, motor_cur = 0;

// 时间差计算
static uint32_t safe_time_diff(uint32_t current, uint32_t previous)
{
    return (current >= previous) ? (current - previous) : (UINT32_MAX - previous + current + 1);
}

void temp_pid_Init(void)
{
    temp_pid.SetTemp = PileTargetTempterature; // 设定的预期温度
    temp_pid.ActualTemp = 0.0;                 // 实际温度
    temp_pid.err = 0.0;                        // 当前次实际与理想的偏差
    temp_pid.err_last = 0.0;                   // 上一次的偏差
    temp_pid.integral = 0.0;                   // 积分值
    temp_pid.Kp = 8.0;                         // 比例系数 3.3-> 12
    temp_pid.Ki = 0.3;                         // 积分系数
    temp_pid.Kd = 5;                           // 微分系数 1-> 5
}

// 限制占空比在10%-100%之间
/*
    克服热惯性（热量的“延迟性”）,温度传导慢，引入输入电流作为辅助参数，
    动态调整风扇的最低转速，确保在温度快速上升时风扇能及时响应，提供足够的冷却效果。
阶段    电流状态      风扇策略 (正向逻辑)
轻载区 输入 < 5A     10% ~ 20%
额定区 输入 5A - 12A 25% ~ 60%
极限区 输入 > 14A    80% - 100%
*/
uint8_t limit_duty(float duty)
{
    // FanMinSpeed1 = 85，FanMinSpeed2 = 15，FanMinSpeed3 = 15
    // SpeedCurrent1 = 5.0、SpeedCurrent2 = 11.0、SpeedCurrent3 = 18.0
    // if ((DCDC_Current_IN < SpeedCurrent1) && (duty < FanMinSpeed1))
    //     return (FanMinSpeed1 + duty);
    // else if ((DCDC_Current_IN < SpeedCurrent2) && (duty < FanMinSpeed2))
    //     return (FanMinSpeed2 + duty);
    // else if ((DCDC_Current_IN < SpeedCurrent3) && (duty < FanMinSpeed3))
    //     return (FanMinSpeed3 + duty);
    // else if ((DCDC_Current_IN >= SpeedCurrent3) && (duty < FanMinSpeed3))
    //     return (FanMinSpeed3 + duty);
    // duty += FanMinSpeed1;
    // if (duty > 100.0f)
    //     return 100;

    /*
    PI 程序（大脑）：盯着温度计。如果温度高了，它就喊“加点风”，如果温度低了，它就喊“减点风”。
    电流判断（本能/反射）：盯着电流表。如果电流到了 15A，
    不管大脑（PI）是不是在发呆，它都必须保证风扇转速最低不能低于 70%，因为硬件快烧了。

    */
    float final_duty = duty;

    // 1. 输入电流保护 (针对 16A 硬件)
    // 如果电流接近 16A 红线，哪怕 PID 算出来温度不高，也要强制吹风
    if (DCDC_Current_IN > 14.0f)
    {
        if (final_duty < 70.0f)
            final_duty = 70.0f; // 14A以上保底70%
    }
    else if (DCDC_Current_IN > 8.0f)
    {
        if (final_duty < 30.0f)
            final_duty = 30.0f; // 8A以上保底30%
    }

    // 2. 输出电流保护 (针对 6A 硬件)
    // 假设你的 DCDC 转换效率导致输出端也热，可以加一个简单的并列判断
    if (DCDC_Current_OUT > 5.5f && final_duty < 80.0f)
    {
        final_duty = 80.0f;
    }

    // 3. 严格限幅：0-100 范围
    if (final_duty > 100.0f)
        final_duty = 100.0f;
    if (final_duty < 0.0f)
        final_duty = 0.0f;

    return (uint8_t)final_duty;
    return (uint8_t)round(duty);
}

// PID温度控制函数
void temp_control(float current_temp)
{
    uint32_t current_time = HAL_GetTick();
    // 计算时间差（毫秒）
    float delta_time = (temp_pid.last_time == 0) ? 0.1f : safe_time_diff(current_time, temp_pid.last_time) / 1000.0;
    if (delta_time <= 0)
        delta_time = 0.1f;

    // 计算误差
    float error = current_temp - (float)temp_pid.SetTemp;

    if (temp_pid.last_time == 0)
    {
        temp_pid.err_last = error;
    }

    // 比例项
    float proportional = temp_pid.Kp * error;

    // 积分项（带抗饱和）
    temp_pid.integral += error * delta_time;

    // 积分限幅防止积分饱和
    if (temp_pid.integral > 60.0f / temp_pid.Ki)
        temp_pid.integral = 60.0f / temp_pid.Ki;
    if (temp_pid.integral < -10.0f / temp_pid.Ki)
        temp_pid.integral = -10.0f / temp_pid.Ki;

    float integral_term = temp_pid.Ki * temp_pid.integral;

    // 微分项
    float derivative = 0.0f;
    if (delta_time > 0 && temp_pid.err_last != error)
    {
        derivative = (error - temp_pid.err_last) / delta_time;
    }
    float derivative_term = temp_pid.Kd * derivative;

    // --- 前馈偏置 (Base Offset) ---
    // 为了实现 17°C 起转：Kp * (17 - 20) + Base = 0
    // 12.0 * (-3) + 36 = 0。所以 Base 设为 36.0f
    float base_offset = 36.0f;

    // 计算总输出
    float output = proportional + integral_term + derivative_term + base_offset;

    if (output < 0)
        output = 0;

    // 转换为占空比
    uint8_t duty = limit_duty(output); // 根据电流情况调整占空比

    // 更新状态
    temp_pid.err_last = error;
    temp_pid.last_time = current_time;

    // 调整风扇转速
    PWM_SETState(PWM_FAN_ctrl1, 25000, duty, 1);
}

// 根据电流值获取周期参数
CycleParams get_cycle_params(float current)
{
    CycleParams params;

    if (current < (Blow_ParaStructure[0].Current * PileNum))
    {
        params.off_time = Blow_ParaStructure[0].Interval * 1000;
        params.on_time = Blow_ParaStructure[0].Time * 100;
    }
    else if (current < (Blow_ParaStructure[1].Current * PileNum))
    {
        params.off_time = Blow_ParaStructure[1].Interval * 1000;
        params.on_time = Blow_ParaStructure[1].Time * 100;
    }
    else if (current < (Blow_ParaStructure[2].Current * PileNum))
    {
        params.off_time = Blow_ParaStructure[2].Interval * 1000;
        params.on_time = Blow_ParaStructure[2].Time * 100;
    }
    else if (current < (Blow_ParaStructure[3].Current * PileNum))
    {
        params.off_time = Blow_ParaStructure[3].Interval * 1000;
        params.on_time = Blow_ParaStructure[3].Time * 100;
    }
    else if (current < (Blow_ParaStructure[4].Current * PileNum))
    {
        params.off_time = Blow_ParaStructure[4].Interval * 1000;
        params.on_time = Blow_ParaStructure[4].Time * 100;
    }
    else
    {
        params.off_time = Blow_ParaStructure[4].Interval * 1000;
        params.on_time = Blow_ParaStructure[4].Time * 100;
    }

    return params;
}

// 设置GPIO状态
void set_gpio_state(uint8_t state)
{
    if (state)
    {
        HSD_H2out_ctrl_ENABLE;
    }
    else
    {
        HSD_H2out_ctrl_DISABLE;
    }
    gpio_state = state;
}

// 周期吹扫
void gpio_control_process(void)
{
    static uint32_t last_switch_time = 0;
    static uint8_t first_run = 1;
    uint32_t current_time = HAL_GetTick();

    if (first_run)
    {
        // 第一次运行时立即设置初始状态
        set_gpio_state(0);
        last_switch_time = current_time;
        first_run = 0;
        return;
    }

    Sys_bronx_data.DC_IN_I_TOTAL_PRO = DCDC_Current_IN;
    CycleParams params = get_cycle_params(Sys_bronx_data.DC_IN_I_TOTAL_PRO);
    uint32_t required_duration = gpio_state ? params.on_time : params.off_time;
    uint32_t elapsed_time = safe_time_diff(current_time, last_switch_time);

    if (elapsed_time >= required_duration)
    {
        set_gpio_state(!gpio_state);
        last_switch_time = current_time;
    }
}

void Test_gpio_control_process(void)
{
    static uint32_t last_switch_time = 0;
    static uint8_t first_run = 1;
    uint32_t current_time = HAL_GetTick();

    if (first_run)
    {
        // 第一次运行时立即设置初始状态
        set_gpio_state(0);
        last_switch_time = current_time;
        first_run = 0;
        return;
    }

    CycleParams params;
    params.off_time = TestBlowInterval * 1000;
    params.on_time = TestBlowTime * 100;
    uint32_t required_duration = gpio_state ? params.on_time : params.off_time;
    uint32_t elapsed_time = safe_time_diff(current_time, last_switch_time);

    if (elapsed_time >= required_duration)
    {
        set_gpio_state(!gpio_state);
        last_switch_time = current_time;
    }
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
        // 第一次运行时立即设置初始状态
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

ErrorStatus startBlow(void)
{
    static uint32_t last_switch_time = 0;
    static uint8_t first_run = 1, cnt = 0;
    uint32_t current_time = HAL_GetTick();

    if (first_run)
    {
        // 第一次运行时立即设置初始状态
        set_gpio_state(1);
        last_switch_time = current_time;
        first_run = 0;
        return ERROR;
    }

    uint32_t elapsed_time = safe_time_diff(current_time, last_switch_time);

    if (elapsed_time >= 500)
    {
        set_gpio_state(!gpio_state);
        last_switch_time = current_time;
        cnt++;
        if (cnt > (((uint8_t)blowNum << 1) - 1))
        {
            cnt = 0;
            first_run = 1;
            return SUCCESS;
        }
        else
        {
            return ERROR;
        }
    }
    else
    {
        return ERROR;
    }
}

void shutBlow(void)
{
    static uint32_t last_switch_time = 0;
    static uint8_t first_run = 1;
    uint32_t current_time = HAL_GetTick();

    if (first_run)
    {
        // 第一次运行时立即设置初始状态
        set_gpio_state(1);
        last_switch_time = current_time;
        first_run = 0;
    }
    CycleParams params;
    params.off_time = 3000;
    params.on_time = 500;
    uint32_t required_duration = gpio_state ? params.on_time : params.off_time;
    uint32_t elapsed_time = safe_time_diff(current_time, last_switch_time);

    if (elapsed_time >= required_duration)
    {
        set_gpio_state(!gpio_state);
        last_switch_time = current_time;
    }
}

ErrorStatus delay_ms(uint32_t ms)
{
    static uint32_t delay_start_time = 0;
    static uint8_t in_delay = 0;
    uint32_t current_time = HAL_GetTick();

    if (!in_delay)
    {
        // 开始新的延时
        delay_start_time = current_time;
        in_delay = 1;
        return ERROR; // 刚刚开始延时，还未完成
    }

    uint32_t elapsed_time = safe_time_diff(current_time, delay_start_time);

    if (elapsed_time >= ms)
    {
        in_delay = 0; // 延时结束，准备下一次延时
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

static void TIM1_Base_MspInit(TIM_HandleTypeDef *tim_baseHandle)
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

static void TIM1_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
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

void System_StatusSW(void)
{
    static uint8_t BlowTimeFlag = 0, DCTimeFlag = 0, DcStartVolCnt = 0, TestBlowTimeFlag = 0, SampleTimeFlag = 0,
                   shutdownCNT = 0, DcClose = 0, AlarmCnt = 0, AlarmTimeFlag = 0, TempTimeFlag = 0;
    static uint16_t cnt = 0;
    ErrorStatus self_Status;
    StandbyCheck();
    switch (BAT_realtimeInfo.systemStatus)
    {
    case SYSTEM_STANDBY:
        // 收到指令开机
        if (System_Start == 1)
        {
            BAT_realtimeInfo.systemStatus = SYSTEM_STARTING;
					 
            System_Start = 0;
        }
        else if (System_Start == 2 || StandbyFlag == 1)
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
            goto error;
        }

        if (InH2PressProtSW)
        {
            self_Status = InH2_PressSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = InH2_PressSensor_Error;
                goto error;
            }
        }

        H2BotPrseeProtSW = 0;
        if (H2BotPrseeProtSW)
        {
            self_Status = H2_PressSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = H2_PressSensor_Error;
                goto error;
            }
        }

        EvnTempProtSW = 0;
        if (EvnTempProtSW)
        {
            self_Status = Evn_TempSensor_Check();
            if (self_Status == ERROR)
            {
                System_ParaStructure.BugNumber = Evn_TempSensor_Error;
                goto error;
            }
        }

        // 自检正常
        if (delay_ms(2000) == SUCCESS)
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        break;

        // 自检异常
    error:
        BAT_realtimeInfo.systemStatus = SYSTEM_STARTUP_FAILURE;
        break;
    case SYSTEM_STARTING:
//        temp_pid_Init();
//        HSD_H2in_ctrl_ENABLE;
////        PWM_SETState(PWM_FAN_ctrl1, 25000, FanMinSpeed1, 1);
//					PWM_SETState(PWM_FAN_ctrl1, 25000, 30, 1);
//        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
//        {
//            if (startBlow() != ERROR){}
//           //  BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
//            if (DcStartVolCnt == 0 && startBlow() != ERROR)
//            {
//                DcStartVolCnt = 1;
//            }
//            else
//            {
//                if (DCDC_Voltage_IN > 12)
//                {
//                    DcStartVolCnt++;
//                    if (DcStartVolCnt >= 21) // 增加到 20 (即 2 秒稳定时间)
//                    {
//                        // 1. 只有在电压持续稳定后，才真正给 DCDC 下发开启指令
//                    //    DCDC_Start();

//                        // 2. 进入运行模式，开始闭环控制
//                    //    BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
//                        DcStartVolCnt = 0; // 重置计数器供以后使用
//                    }
//                }
//                else
//                {
//                    DcStartVolCnt = 1; // 电压不稳定，重置计数器
//                }
//            }
//        }
//        break;

        temp_pid_Init();
        HSD_H2in_ctrl_ENABLE;
        PWM_SETState(PWM_FAN_ctrl1, 25000, FanMinSpeed1, 1);
        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            if (startBlow() != ERROR)
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
        }
        break;
    case SYSTEM_RUNNING:

        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            gpio_control_process();
            Pile_Protect();
            DCDC_Protect();
        }
        if (Time_JumpEdge(&TempTimeFlag, &time_1sec) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            temp_control(temp_current);
        }
        if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
        {

            // todo 新DCDC的API暂未开通参数接口
            if (DcStartVolCnt >= 10 && sys_data.dcdc_ctrl != 0)
            {
                // updateRunCurrent(motor_vol,motor_cur);
                runCurrent = (sys_data.dcdc_ctrl >> 8);
                TargetVoltage = (sys_data.dcdc_ctrl & 0xFF);
                if (cnt++ < 600)
                {
                    // CurrentInc(runCurrent, TargetVoltage);
                    DCDC_Control(runCurrent, TargetVoltage, 1);
                }
                else
                {
                    DCDC_Control(20, TargetVoltage, 1);
                    cnt = 0;
                }
                DcClose = 0;
            }
        }
        if (System_Start == 2 || StandbyFlag == 1 || DCDC_Fault_num != 0)
        {
            if (DCDC_Fault_num != 0)
            {
                BAT_realtimeInfo.DcState = 1;
                BAT_realtimeInfo.DcErrFlag = DCDC_Fault_num;
                BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            }

            if ((StandbyFlag == 1) && ((uint32_t)DCDC_Voltage_OUT >= constVol2))
                BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
            System_Start = 0;
        }
        break;
    case SYSTEM_SHUTTING_DOWN:

					if(System_Start == 3){
						DCDC_SoftStop();
						System_Start = 0;
					}

        if (Time_JumpEdge(&DCTimeFlag, &time_50ms) != 0)
        {
            if (((DcClose & 0x80) == 0) && (CurrentDec(TargetVoltage) != 0))
            {
                DcClose |= 0x80;
                BAT_realtimeInfo.Hy_TotalWh += BAT_realtimeInfo.Hy_CurrentWh;
                BAT_realtimeInfo.Hy_CurrentWh = 0;
                DcStartVolCnt = 0;
            }
        }

        if ((DcClose & 0x80) != 0)
        {
            HSD_H2in_ctrl_DISABLE;
            PWM_SETState(PWM_FAN_ctrl1, 25000, 60, 1); // must be run to fall temp
            if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
            {
                shutBlow();
                shutdownCNT++;
            }
            if ((Pile_Temperature <= 40) || (shutdownCNT >= 100))
            {
                PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
                HSD_H2out_ctrl_DISABLE;
                sys_stopping_flag = 0;
                if (sys_error == 0)
                    BAT_realtimeInfo.systemStatus = SYSTEM_SHUTDOWN;
                else
                    BAT_realtimeInfo.systemStatus = SYSTEM_PROTECT_SHUTDOWN;
                shutdownCNT = 0;
                DcClose = 0;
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
            if (StandbyFlag == 1)
                ProtectEnterLP();
        }
        break;
    case SYSTEM_CRITICAL_SHUTDOWN:
        //
        break;
    case SYSTEM_ALARM:
        if (Time_JumpEdge(&DCTimeFlag, &time_100ms) != 0)
        {
            updateRunCurrent(motor_vol, motor_cur);
            AlarmCurrentDec(runCurrent * 0.5f, TargetVoltage);
        }
        if (Time_JumpEdge(&AlarmTimeFlag, &time_1sec) != 0)
        {
            if (System_ParaStructure.BugNumber == 0)
                AlarmCnt++;
            else
                AlarmCnt = 0;
            if (AlarmCnt >= 10)
            {
                AlarmCnt = 0;
                BAT_realtimeInfo.systemStatus = SYSTEM_RUNNING;
            }
            Pile_Alarm();
            DCDC_Alarm();
        }
        if (Time_JumpEdge(&BlowTimeFlag, &time_100ms) != 0)
        {
            gpio_control_process();
        }
        if (Time_JumpEdge(&TempTimeFlag, &time_50ms) != 0)
        {
            float temp_current = (float)Get_SC_Temp(SC_FCtemp);
            temp_control(temp_current);
            Pile_Protect();
            DCDC_Protect();
        }
        if (DCDC_Fault_num != 0)
            BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
        break;
    case SYSTEM_STARTUP_FAILURE:
        ProtectEnterLP();
        break;
    case SYSTEM_TEST:
        if (IO_TypeStructure.bit.bit2 == 1)
        {
            HSD_H2in_ctrl_ENABLE;
            DC_FAN_ENABLE;
        }
        else
        {
            HSD_H2in_ctrl_DISABLE;
            DC_FAN_DISABLE;
        }
        if (IO_TypeStructure.bit.bit3 == 1)
        {
            PWM_SETState(PWM_FAN_ctrl1, 25000, TestFanSpeed, 1);
        }
        else
        {
            PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
        }
        if (IO_TypeStructure.bit.bit8 == 0)
        {
            if (IO_TypeStructure.bit.bit4 == 1)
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
            if (IO_TypeStructure.bit.bit9 == 1)
            {
                if (Time_JumpEdge(&TestBlowTimeFlag, &time_100ms) != 0)
                {
                    Test_gpio_control_process();
                }
            }
            else
            {
                HSD_H2out_ctrl_DISABLE;
            }
        }

        if (IO_TypeStructure.bit.bit5 == 1)
        {
            HSD_heat_ctrl_ENABLE;
        }
        else
        {
            HSD_heat_ctrl_DISABLE;
        }
        if (IO_TypeStructure.bit.bit6 == 1)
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
        if (IO_TypeStructure.bit.bit10 == 1)
        {
            Test_pulse_control_process();
            if (pulse_test_flag == 0)
            {
                Pulse_GPIO_Init();
                pulse_test_flag = 1;
            }
        }
        else
        {
            if (pulse_test_flag == 1)
            {
                pulse_test_flag = 0;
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
            BAT_realtimeInfo.Hy_SOC = 0;
        else
            BAT_realtimeInfo.Hy_SOC = (HyCylinderCapacity - temp) * 100 / HyCylinderCapacity;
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
}

void Init_BAT_Info(void)
{
    memset(&BAT_baseInfo, 0, sizeof(BAT_baseInfo_TypeDef));
    memset(&BAT_realtimeInfo, 0, sizeof(BAT_realtimeInfo_TypeDef));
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
        runCurrent = (power + constPower1 * 10) / DCDC_Voltage_IN;
    }
    else if (DCDC_Voltage_OUT <= constVol2)
    {
        runCurrent = (power + constPower2 * 10) / DCDC_Voltage_IN;
    }
    else
    {
        runCurrent = power / DCDC_Voltage_IN;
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
 * @brief 错误监控与报告函数
 * @note  在 while(1) 循环中调用，负责监听中断上报的错误并执行响应
 */
void DCDC_Error_Monitor_Task(System_Interface_t *interface)
{
    static DCDC_Error_t reported_error = DCDC_OK;

    // 1. 快速检查：如果没有错误，直接退出，不占用 CPU
    if (interface->error_code == reported_error)
    {
        return;
    }

    reported_error = interface->error_code;

    // 3. 只有发生错误（且是新错误）时才进入 switch
    if (reported_error != DCDC_OK)
    {
        // 软件安全：确保指令位同步关闭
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
        // 错误被手动清除，告知上位机系统已恢复正常
    }
}
