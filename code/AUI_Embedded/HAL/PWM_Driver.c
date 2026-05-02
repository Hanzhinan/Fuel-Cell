#include "PWM_Driver.h"

// 全局变量
static volatile uint32_t fan1_period = 0;
static volatile uint32_t fan2_period = 0;
static volatile uint32_t fan1_last_capture = 0;
static volatile uint32_t fan2_last_capture = 0;
static volatile uint8_t fan1_capture_count = 0;
static volatile uint8_t fan2_capture_count = 0;
uint16_t FAN_Duty_Data;

// FIXEME: Temporary Solution
static uint8_t DUTY_FIXE(uint16_t duty)
{
    duty = 100 - duty;
    if (duty >= 50)
    {
        duty = 33 * (duty - 50) / 50 + 25;
    }
    else
    {
        duty = 25 * duty / 50;
    }

    return duty;
}

void PWM_SETState(uint32_t Channel, uint32_t freq, uint16_t duty, char state)
{
    // 1. 定义关键参数
    uint32_t tim_clk = 168000000; // TIM1时钟 = 84MHz
    uint16_t prescaler = 17 - 1;  // 预分频值，将84MHz分频为5MHz计时频率 168 - 1;   // 预分频值，将84MHz分频为1MHz计时频率
    uint32_t arr;                 // 自动重装载值
    uint32_t ccr;                 // 捕获比较值（决定占空比）

    // 2. 计算ARR值 (必须为正整数)
    // 公式：ARR = (定时器时钟 / (预分频器 + 1) / 目标频率) - 1
    // 代入：ARR = (84MHz / 84 / 25000Hz) - 1 = (1MHz / 25000) - 1 = 40 - 1 = 39
    arr = (tim_clk / (prescaler + 1) / freq) - 1;

    // duty = DUTY_FIXE(duty);
    if (duty > 100)
        duty = 100;
    else if (duty < 0)
        duty = 0;

    FAN_Duty_Data = duty;

    // 3. 根据占空比计算CCR值
    // 公式：CCR = (ARR + 1) * (占空比%) / 100
    ccr = (arr + 1) * duty / 100; // 先乘后除，使用整数运算

    // 4. 安全的配置顺序：先停止，再改参数，最后按需启动
    // HAL_TIM_PWM_Stop(&htim1, Channel); // 先停止当前通道输出

    // __HAL_TIM_SET_PRESCALER(&htim1, prescaler); // 设置预分频
    // __HAL_TIM_SetAutoreload(&htim1, arr);       // 设置ARR
    // __HAL_TIM_SetCompare(&htim1, Channel, ccr); // 设置CCR（占空比）

    // // 5. 根据state参数决定是否启动输出
    // if (state)
    // {
    //     HAL_TIM_PWM_Start(&htim1, Channel);
    // }
    // 4. 优化：仅在必要时才停止/配置定时器
    // 如果 ARR（频率）没变，其实只需要更新 CCR（占空比）
    // 在 25kHz 的高频下，如果你的 PID 每 100ms 调用一次这个函数，
    // 风扇驱动电路会经历瞬时的停顿，这可能产生**电磁噪音（滋滋声）**或导致驱动芯片保护。

    if (__HAL_TIM_GetAutoreload(&htim1) != arr)
    {
        __HAL_TIM_SetAutoreload(&htim1, arr);
    }

    __HAL_TIM_SetCompare(&htim1, Channel, ccr);

    if (state)
    {
        // 只有在没启动时才启动，避免重复调用导致波形中断
        HAL_TIM_PWM_Start(&htim1, Channel);
    }
    else
    {
        HAL_TIM_PWM_Stop(&htim1, Channel);
    }
}

/**
 * @brief  启动风扇频率测量
 * @param  无
 * @retval 无
 */
void FAN_FG_Start(void)
{
    // 启动输入捕获中断
    HAL_TIM_IC_Start_IT(&htim4, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_IT(&htim4, TIM_CHANNEL_2);

    // 启动定时器
    HAL_TIM_Base_Start(&htim4);
}

/**
 * @brief  输入捕获回调函数
 * @param  htim: 定时器句柄
 * @retval 无
 */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM4)
    {
        // 通道1捕获
        if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_1)
        {
            uint32_t current_capture = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1);

            if (fan1_capture_count == 0)
            {
                fan1_last_capture = current_capture;
                fan1_capture_count = 1;
            }
            else
            {
                uint32_t period = (current_capture > fan1_last_capture) ? (current_capture - fan1_last_capture) : (0xFFFF - fan1_last_capture + current_capture);

                if (period > 0 && period < 0xFFFF)
                {
                    fan1_period = period;
                }
                fan1_capture_count = 0;
            }
        }

        // 通道2捕获
        else if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_2)
        {
            uint32_t current_capture = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);

            if (fan2_capture_count == 0)
            {
                fan2_last_capture = current_capture;
                fan2_capture_count = 1;
            }
            else
            {
                uint32_t period = (current_capture > fan2_last_capture) ? (current_capture - fan2_last_capture) : (0xFFFF - fan2_last_capture + current_capture);

                if (period > 0 && period < 0xFFFF)
                {
                    fan2_period = period;
                }
                fan2_capture_count = 0;
            }
        }
    }
}

/**
 * @brief  获取风扇转速
 * @param  Channel: 风扇通道 (1或2)
 * @retval 风扇转速 (RPM)
 */
float Get_FAN_FG(uint32_t Channel)
{
    uint32_t period = 0;
    float frequency = 0.0f;
    float FanSpeed = 0.0f;

    // 根据通道选择周期值
    switch (Channel)
    {
    case 1:
        period = fan1_period;
        break;
    case 2:
        period = fan2_period;
        break;
    default:
        return 0.0f;
    }

    // 计算频率 (84MHz计数频率)
    if (period > 0)
    {
        frequency = 84000000.0f / (float)period; // 84MHz / 周期
    }
    else
    {
        return 0.0f; // 没有有效测量
    }

    // 计算转速 (RPM)
    // 假设风扇每转产生2个脉冲
    FanSpeed = (frequency * 60.0f) / 2.0f;

    return FanSpeed;
}
