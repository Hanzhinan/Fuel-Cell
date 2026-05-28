#include <stdint.h>
#include <stdbool.h>
#include "tim.h"
#include "main.h"
#include "sys_prot.h"
#include "sys_ctrl.h"
#include "Sys_Config.h"

// --- 定义常量与配置 ---
#define PWM_FREQ_HZ         100000.0f // 开关频率 100kHz
#define MAX_DUTY_CYCLE      0.80f     // Boost电路最大占空比限制 (防止短路/饱和)
#define MIN_DUTY_CYCLE      0.0f      // 最小占空比
#define V_IN_MIN_PROTECT    20.0f     // 输入欠压保护阈值
#define V_OUT_MAX_PROTECT   52.0f     // 输出过压保护阈值
#define TEMP_MAX_PROTECT    85.0f     // 过温保护阈值 (摄氏度)
#define TS                  0.0001f   // 控制周期 (10kHz loop, 100us)

// --- 数据结构定义 ---

// 输入信号结构体
typedef struct {
    float target_i_in;    // 目标输入电流 (A) - 来自整车控制器(VCU)
    float target_v_out;   // 目标输出电压 (V) - 通常为48V
    float v_in;           // 当前输入电压 (V)
    float i_in;           // 当前输入电流 (A)
    float v_out;          // 当前输出电压 (V)
    float i_out;          // 当前输出电流 (A)
    float temperature;    // 功率模块温度 (degC)
    bool  enable_cmd;     // 使能指令
} DCDC_Input_t;

// 输出信号结构体
typedef struct {
    float pwm_duty;       // 计算出的占空比 (0.0 - 1.0)
    float pwm_freq;       // 开关频率 (Hz)
    bool  enable_out;     // 硬件使能信号
    uint8_t status_code;  // 状态码 (0:正常, 1:过压, 2:过温, etc.)
} DCDC_Output_t;

// PID 控制器结构体
typedef struct {
    float kp;             // 比例系数
    float ki;             // 积分系数
    float integrator;     // 积分器状态
    float out_max;        // 输出限幅最大值
    float out_min;        // 输出限幅最小值
} PID_Controller_t;

// DCDC 系统内部状态
typedef struct {
    PID_Controller_t voltage_pid;
    PID_Controller_t current_pid;
    bool is_soft_starting;
    float soft_start_v_ref; // 软启动斜坡电压
} DCDC_Context_t;

static DCDC_Context_t dcdc_ctx;
static uint8_t dcdc_initialized = 0;

// --- 函数声明 ---
void PID_Init(PID_Controller_t *pid, float kp, float ki, float min, float max);
float PID_Update(PID_Controller_t *pid, float target, float measured);
void DCDC_Init(DCDC_Context_t *ctx);
DCDC_Output_t DCDC_Control_Step(DCDC_Context_t *ctx, DCDC_Input_t input);

// --- 实现部分 ---

// 1. PID 初始化
void PID_Init(PID_Controller_t *pid, float kp, float ki, float min, float max) {
    pid->kp = kp;
    pid->ki = ki;
    pid->integrator = 0.0f;
    pid->out_min = min;
    pid->out_max = max;
}

// 2. PID 计算 (增量式或位置式，这里采用带抗饱和的位置式)
float PID_Update(PID_Controller_t *pid, float target, float measured) {
    float error = target - measured;
    
    // 比例项
    float p_term = pid->kp * error;
    
    // 积分项 (离散化: Integral = Integral + Ki * Error * T)
    // 注意：实际工程中通常会把Ts合并在Ki中
    pid->integrator += pid->ki * error * 0.1f;//TS
    
    // 积分抗饱和 (Anti-windup)
    if (pid->integrator > pid->out_max) pid->integrator = pid->out_max;
    if (pid->integrator < pid->out_min) pid->integrator = pid->out_min;
    
    float output = p_term + pid->integrator;
    
    // 输出限幅
    if (output > pid->out_max) output = pid->out_max;
    if (output < pid->out_min) output = pid->out_min;
    
    return output;
}

// 3. DCDC 控制器初始化
void DCDC_Contrl_Init(DCDC_Context_t *ctx) {
    // 针对 Boost 24V->48V 的 PID 参数 (需根据实际传递函数整定)
    // 电压环通常较慢，电流环较快
    PID_Init(&ctx->voltage_pid, 0.01f, 0.01f, 0.0f, MAX_DUTY_CYCLE);
//    PID_Init(&ctx->current_pid, 0.05f, 0.008f, 0.0f, MAX_DUTY_CYCLE);
	PID_Init(&ctx->current_pid, 0.015f, 0.02f, 0.0f, MAX_DUTY_CYCLE);
	
    ctx->is_soft_starting = true;
    ctx->soft_start_v_ref = 24.0f;// 从输入电压开始软起
	
	// 设置TIM3通道3的脉冲值（占空比）
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);
    
    // 启动PWM定时器
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
}

// 4. 核心控制算法 (在定时中断或主循环中调用)
DCDC_Output_t DCDC_Control_Step(DCDC_Context_t *ctx, DCDC_Input_t input) {
    DCDC_Output_t output;
    
    // 初始化默认输出
    output.pwm_freq = PWM_FREQ_HZ;
    output.enable_out = false;
    output.pwm_duty = 0.0f;
    output.status_code = 0;

    // --- 保护逻辑 (Fault Check) ---
    if (input.temperature > TEMP_MAX_PROTECT) {
        output.status_code = 2; // 过温错误
        return output; // 直接返回，关闭输出
    }
    if (input.v_out > V_OUT_MAX_PROTECT) {
        output.status_code = 1; // 输出过压
        return output;
    }
    if (input.v_in < V_IN_MIN_PROTECT) {
        output.status_code = 3; // 输入欠压
        return output;
    }

    // --- 使能逻辑 ---
    if (!input.enable_cmd) {
        // 复位积分器，准备下次启动
        ctx->voltage_pid.integrator = 0;
        ctx->current_pid.integrator = 0;
        ctx->is_soft_starting = true;
        ctx->soft_start_v_ref = input.v_in;
        return output;
    }

    output.enable_out = true;

    // --- 软启动逻辑 (Soft Start) ---
    // 缓慢提升电压参考值，防止浪涌电流
    float effective_v_target = input.target_v_out;
    
    if (ctx->is_soft_starting) {
        ctx->soft_start_v_ref += 0.5f; // 每次调用增加0.5V (需根据调用频率调整斜率)
        if (ctx->soft_start_v_ref >= input.target_v_out) {
            ctx->soft_start_v_ref = input.target_v_out;
            ctx->is_soft_starting = false;
        }
        effective_v_target = ctx->soft_start_v_ref;
    }

    // --- 双闭环控制计算 ---

    // 1. 电压环计算 (CV): 目标是输出电压
    // Boost: 增加占空比 -> 增加电压
	float duty_cv = PID_Update(&ctx->voltage_pid, effective_v_target, input.v_out);

    // 2. 电流环计算 (CC): 目标是输入电流
    // Boost: 增加占空比 -> 增加输入电流
    // 注意：这里我们计算的是"允许的最大占空比"来维持电流
    float duty_cc = PID_Update(&ctx->current_pid, input.target_i_in, input.i_in);

    // --- 最小选择策略 (Min-Select) ---
    // 逻辑：
    // 如果电压环想要 0.5 的占空比来维持 48V，
    // 但电流环发现 0.5 会导致输入电流超过 target_i_in，电流环会计算出一个较小的占空比 (比如 0.3)。
    // 取最小值 0.3，此时系统工作在恒流输入模式，输出电压会跌落。
    // 反之，如果电流很小，电流环输出饱和最大值，电压环起主导作用。
    
    float final_duty = duty_cc;//duty_cv
//    if (duty_cc < final_duty) {
//        final_duty = duty_cc;
//    }
//	if(input.v_out > effective_v_target + 2)
//	{
//		final_duty = duty_cv;
//	}

    // --- 最终安全限幅 ---
    if (final_duty > MAX_DUTY_CYCLE) final_duty = MAX_DUTY_CYCLE;
    if (final_duty < MIN_DUTY_CYCLE) final_duty = MIN_DUTY_CYCLE;

    output.pwm_duty = final_duty;

    return output;
}

/**
  * @brief  DCDC控制函数 - 30A AUDI版本
  * @param  Current_Taget: 目标电流值 (A)
  * @param  Voltage_Taget: 目标电压值 (V)
  * @param  DCDC_ONOFF_Set: DCDC开关控制 (0:关闭, 1:开启)
  * @retval 状态码 (0:成功, 1:电压参数错误, 2:电流参数错误, 3:输入电压不足, 4:温度保护)
  */
uint8_t DCDC_Control_30AUDI_V1_0(float Current_Taget, float Voltage_Taget, uint8_t DCDC_ONOFF_Set)
{
#if 0
    static uint32_t control_counter = 0;
    DCDC_Input_t input;
    DCDC_Output_t output;
    
    // --- 参数有效性检查 ---
    if (Voltage_Taget < 20.0f || Voltage_Taget > 52.0f) {
        return 1; // 电压参数错误：20-52V范围
    }
    
    if (Current_Taget < 0.0f || Current_Taget > 30.0f) {
        return 2; // 电流参数错误：0-30A范围
    }
    
    if (DCDC_ONOFF_Set > 1) {
        return 5; // 开关参数错误（可以定义新的错误码）
    }
    
    // --- 初始化DCDC控制器 ---
    if (!dcdc_initialized) {
        DCDC_Contrl_Init(&dcdc_ctx);
        dcdc_initialized = 1;
        control_counter = 0;
    }
    
    control_counter++;
    
    // --- 读取实时测量值 ---
    input.v_in = DCDC_Voltage_IN;
    input.i_in = DCDC_Current_IN;
    input.v_out = DCDC_Voltage_OUT;
    input.i_out = DCDC_Current_OUT;
    input.temperature = 0;//DC_Temperature;
    
    // 设置控制目标
    input.target_v_out = Voltage_Taget;
    input.target_i_in = Current_Taget;
    input.enable_cmd = (DCDC_ONOFF_Set == 1);
    
    // --- 执行DCDC控制算法 ---
    output = DCDC_Control_Step(&dcdc_ctx, input);
    
    // --- 根据控制结果更新PWM硬件 ---
    if (output.enable_out) {
        // 设置PWM占空比
         __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, output.pwm_duty*279);
        // 使能PWM输出
		if (HAL_TIM_PWM_GetState(&htim3) != HAL_TIM_STATE_READY) {
		HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
        }
    } else {
        // 关闭PWM输出
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);
		HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
    }
#endif
	return 0;
}

void DCDC_Contrl_Test(uint8_t state)
{
	// 设置TIM3通道3的脉冲值（占空比）
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, 0);
    
    // 启动PWM定时器
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);
	
	if(state)
	{

		__HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, 0.85f*280);
		
		if (HAL_TIM_PWM_GetState(&htim3) != HAL_TIM_STATE_READY) {
		HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);
    }
	}
}

