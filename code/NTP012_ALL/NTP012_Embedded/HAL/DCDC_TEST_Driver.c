#include "DCDC_TEST_Driver.h"
#include "swo_log.h"

/*
 * DCDC 双闭环控制程序
 * 设计要求：
 * 1. 电压外环 (500Hz) + 电流内环 (10kHz)
 * 2. 自适应前馈 + 实时电压跌落补偿
 * 3. CV/CC 模式自动切换
 * 4. 积分分离与抗饱和优化
 * 5. 分段式斜率控制 (2A/s上升, 10A/s下降)
 * 6. 硬件保护：超流关断、占空比限幅
 */

/* ========== PID控制器结构体 ========== */
typedef struct
{
    float Kp;           // 比例增益
    float Ki;           // 积分增益
    float integral;     // 积分项
    float out;          // 输出值
    float integral_max; // 积分上限
    float integral_min; // 积分下限
} PID_Controller_t;

static inline void DCDC_ForceShutdown(DCDC_Error_t err);

/************************************************************
 *                     物理参数与限制
 ************************************************************/
/* 控制参数 */
#define V_ERR_THRESHOLD 2.0f // 电压误差积分阈值 (图片要求)
#define VOLT_DROP_COMP 0.05f // 电压跌落补偿系数
#define DUTY_MAX 0.75f       // 最大占空比 (85%)
#define DUTY_MIN 0.05f       // 最小占空比 (5%)

#define V_ 30.0f // 母线目标电压 48V

#define V_BUS_TARGET V_ // 母线目标电压 48V
#define V_BUS_MAX_LINIT (V_ + 10.0f)
#define V_IN_MAX_LIMIT 15.0f                // 未用
#define V_IN_MIN_LIMIT 12.0f                // 5 gai
#define I_MAX_LIMIT 6.0f                    // 最大输入电流
#define I_CRITICAL_LIMIT 20.0f              // 尖峰电流
#define DCDC_LEB_CURRENT_SPIKE_DELTA_A 3.0f /* LEB电流尖峰判断阈值：当前输入电流比上一可信值突高超过该值时，认为可能采到MOS开关噪声 */
#define DCDC_LEB_HOLD_MAX_TICKS 2U          /* LEB最多连续保持2个10kHz控制周期，避免真实电流上升时被长期隐藏 */
#define DCDC_DEBUG_LOG_INTERVAL_MS 500U     /* DCDC调试快照打印周期：由100ms低频任务调用，实际500ms输出一次，避免影响10kHz控制中断 */
#define DCDC_DCM_OV_DEADBAND_V 0.5f         /* DCM输出过压修正死区：输出只高出目标0.5V以内不降duty，避免轻微ADC抖动导致占空比来回跳。 */
#define DCDC_DCM_OV_TRIM_KP 0.02f           /* DCM输出过压修正比例：输出每高1V，先尝试降低1% duty，用于验证DCM轻载是否缺少电压反馈。 */
#define DCDC_DCM_OV_TRIM_MAX 0.12f          /* DCM输出过压最大修正量：单次计算最多降低8% duty，避免过压较大时把输出瞬间拉塌。 */
#define ILOOP_INTEGRAL_MAX 0.15f            // 电流环积分最大限幅_未用

float V_BUS_VOLTAGE = V_;      // 目标输出电压值，可通过485调整
float I_IN_ELECTRICITY = 6.0f; // 目标输入电流值，可通过485调整 // 16

/* 电压环PID (100Hz) - 需根据实测整定 */
static PID_Controller_t voltage_loop = {
    .Kp = 0.001f, // 100Hz电压环比例系数 0.03
    .Ki = 0.005f, // 100Hz电压环积分系数 0.05 0.002
    .integral = 0.0f,
    .out = 0.0f,
    .integral_max = 18.0f, // 略大于I_MAX_LIMIT
    .integral_min = -2.0f};

/* 电流环PID (10KHz)  - 需根据实测整定 */
static PID_Controller_t current_loop = {
    .Kp = 0.002f, // 1kHz电流环比例系数 0.01  0.002
    .Ki = 0.001f, // 1kHz电流环积分系数   0.005
    .integral = 0.0f,
    .out = 0.0f,
    .integral_max = 0.15f, // 0.15
    .integral_min = -0.15f};

/* 斜率控制 - 每周期增量 (100kHz) */
#define SLEW_UP_PER_CYCLE (2.0f / ISR_FREQ)   // 2A/s = 0.00002A/周期
#define SLEW_DOWN_PER_CYCLE (1.0f / ISR_FREQ) // 10A/s = 0.0001A/周期

/* 电流环执行周期对应的斜率增量 */
#define SLEW_UP (SLEW_UP_PER_CYCLE * CURRENT_LOOP_DIV)     // 0.00004A/电流环周期
#define SLEW_DOWN (SLEW_DOWN_PER_CYCLE * CURRENT_LOOP_DIV) // 0.0002A/电流环周期

/* 停止参数 */
#define STOP_SLOPE 5.0f       // 停止斜率 (A/s)
#define STOP_CURRENT_MIN 1.0f // 停止电流阈值
#define STOP_TIME_MAX 10.0f   // 最长停止时间(秒)

/* 停止斜率 - 每周期增量 */
#define STOP_SLOPE_PER_CYCLE (STOP_SLOPE / ISR_FREQ)                 // 0.00005A/周期
#define STOP_SLOPE_CURRENT (STOP_SLOPE_PER_CYCLE * CURRENT_LOOP_DIV) // 0.0001A/电流环周期

/* 定义 DCM 边界：15uH 电感在 24V 下纹波 8A，临界点为 4A；在 15V 下为 3.4A */
/* 为了安全，我们将 3.0A 定义为强制进入 DCM 控制模式的阈值 */
#define I_DCM_BOUNDARY 3.0f //

/* ==========全局变量口 ========== */
/* 系统状态 */
// static SystemState_t system_state = SYS_IDLE;
SystemState_t system_state = SYS_IDLE;

static uint16_t volt_loop_counter = 0;
static uint8_t current_loop_counter = 0;

/* 控制变量 */
static float i_ref_target = 0.0f;  // 电压环输出的目标电流
static float i_ref_ramped = 0.0f;  // 经过斜率限制后的目标电流
static float v_in_previous = 0.0f; // 前次输入电压 (用于跌落补偿)
static float duty_cycle = 0.0f;    // 当前占空比

static void PID_ResetIntegral(PID_Controller_t *pid);
static void PID_ClampIntegral(PID_Controller_t *pid, float clamp_value);
static float PID_Compute(PID_Controller_t *pid, float error, bool enable_integral);
extern void update_system_data(void);
static SystemState_t dcdc_log_last_state = SYS_IDLE;

static void DCDC_LogStateChange(SystemState_t next_state, uint32_t reason)
{
    if (next_state != dcdc_log_last_state)
    {
        SWO_LOG_DCDC_EVENT("state", (uint32_t)dcdc_log_last_state, (uint32_t)next_state, reason);
        dcdc_log_last_state = next_state;
    }
}
/************************************************************
 *                     DCDC控制主中断
 ************************************************************/
static uint8_t skip_cnt = 0U;           /* LEB电流样本保持计数：只影响控制用电流，不跳过整个DCDC ISR */
static float leb_last_i_input = 0.0f;   /* 上一次可信输入电流，LEB期间供电流环和模式判断使用 */
static bool leb_i_input_ready = false;  /* 可信输入电流是否已经初始化，避免第一次采样被误判为尖峰 */
static float gDcmVoltageTrimDbg = 0.0f; /* DCM输出过压扣减duty调试值，500ms SWO快照读取，禁止在10kHz中断内直接打印。 */
static float gDcmOverVoltageDbg = 0.0f; /* DCM输出高于目标的电压差调试值，单位V，用于判断过压修正是否触发。 */
static float gDcmCorrectionDbg = 0.0f;  /* DCM电流参考补偿duty调试值，用于和过压扣减量一起判断最终duty来源。 */
static float v_ref_soft = 0.0f;         // 软启动实时目标电压
float ff = 0.0f, fb = 0.0f;             // 前馈
uint16_t debug_step = 0;
float duty_cyclexx = 0.0f;
float duty_cycle1x = 0.0f;

/**
 * @brief DCDC控制中断服务程序
 */
void DCDC_Control_ISR(void)
{
    float v_input = 0.0f;      /* 输入电压，单位V */
    float i_input = 0.0f;      /* ADC原始输入电流，单位A，硬保护仍然使用该值 */
    float i_input_ctrl = 0.0f; /* LEB处理后的控制用输入电流，只给电流环/模式判断使用 */
    float v_bus = 0.0f;        /* 母线输出电压，单位V */
                               //		return ;
    /* ========== 2. 安全底线检查 ========== */

    // LEB前沿消隐
    //    if (skip_cnt > 0)
    //    {
    //        // mos刚打开时噪声高，选择跳过
    //        skip_cnt--;
    //        return;
    //    }

    /* ========== 1. 高速采样 (必须最先执行) ========== */
    ADC_Process_DCDC_FastData();

    v_input = DCDC_Voltage_IN; // 输入电压 (电堆电压)
    i_input = DCDC_Current_IN; // 输入电流
    v_bus = DCDC_Voltage_OUT;  // 母线输出电压
    i_input_ctrl = i_input;

    /* LEB只处理控制用电流：MOS开关尖峰通常表现为输入电流突高，硬过流保护仍使用原始i_input */
    if (system_state == SYS_IDLE)
    {
        skip_cnt = 0U;
        leb_last_i_input = i_input;
        leb_i_input_ready = false;
    }
    else if (leb_i_input_ready == false)
    {
        leb_last_i_input = i_input;
        leb_i_input_ready = true;
    }
    else if (((i_input - leb_last_i_input) > DCDC_LEB_CURRENT_SPIKE_DELTA_A) &&
             (skip_cnt < DCDC_LEB_HOLD_MAX_TICKS))
    {
        skip_cnt++;
        i_input_ctrl = leb_last_i_input;
    }
    else
    {
        skip_cnt = 0U;
        leb_last_i_input = i_input;
    }

    if (system_state != SYS_IDLE)
    {
        static uint16_t over_current_cnt = 0;
        if (i_input >= I_CRITICAL_LIMIT)
        {

            if (++over_current_cnt > 15)
            { // 连续 5ms 欠压才关断
                DCDC_ForceShutdown(DCDC_ERR_OVER_I);
            }
            return;
        }
        else
        {
            over_current_cnt = 0U;
        }

        static uint16_t over_voltage_cnt = 0;

        if (v_bus >= V_BUS_MAX_LINIT)
        {
            if (++over_voltage_cnt > 15)
            { // 连续 5ms 欠压才关断
                DCDC_ForceShutdown(DCDC_ERR_OVER_V);
            }

            return;
        }
        else
        {
            over_voltage_cnt = 0U;
        }

        static uint16_t undervolt_cnt = 0;
        /* 欠压保护 */
        if (v_input <= V_IN_MIN_LIMIT)
        {
            if (++undervolt_cnt > 50)
            { // 连续 5ms 欠压才关断
                DCDC_ForceShutdown(DCDC_ERR_INPUT_UNDER_V);
            }

            return; // 直接退出，不再执行控制
        }
        else
        {
            undervolt_cnt = 0;
        }
    }

    // todo
    // /* 运行条件判定 */
    // // 如果主循环没给指令，或者已经有错误未清除，保持关断
    // if (!g_sys_data.enable_cmd || g_sys_data.error_code != DCDC_OK)
    // {
    //     PWM_Disable(); // 确保安全
    //     g_sys_data.is_running = false;
    //     return;
    // }

    // /* 4. 正常闭环控制逻辑 (PID) */
    // g_sys_data.is_running = true;

    /* ========== 3. 电压外环 ========== */
    if (++volt_loop_counter >= VOLT_LOOP_DIV)
    {
        volt_loop_counter = 0;
        update_system_data();

        if (system_state == SYS_STOPPING)
        {
            /* 在停止模式下，将目标电流设为0 */
            i_ref_target = 0.0f;

            /* 停止电压环积分 */
            // voltage_loop.integral = 0.0f;

            /* 检查是否停止完成 */
            // if (i_input <= STOP_CURRENT_MIN && v_bus <= V_BUS_VOLTAGE)
            if (i_input <= STOP_CURRENT_MIN && v_bus <= (v_input + 5.0f))
            {
                /* 电流已降到阈值以下，完全停止 */
                DCDC_Stop();

                return;
            }
            goto current_loop_section;
        }

        /* 计算电压误差 */
        float voltage_error = V_BUS_VOLTAGE - v_bus;

        /* 积分分离策略 (图片要求)：
         * 1. 限流模式下停止积分
         * 2. 误差超过阈值时停止积分
         */
        bool enable_integral = true;

        if (system_state == SYS_RUN_CC)
        {
            /* 限流模式：立即停止电压环积分 */
            //  enable_integral = false;
        }
        else if (fabs(voltage_error) >= V_ERR_THRESHOLD)
        {
            /* 误差过大：停止积分防止过冲 */
            //  enable_integral = false;
        }

        /* 计算电压环PID输出 (目标电流) */
        i_ref_target = PID_Compute(&voltage_loop, voltage_error, enable_integral);
        PID_ClampIntegral(&voltage_loop, I_IN_ELECTRICITY); // gai2

        if (i_ref_target > I_IN_ELECTRICITY)
        {
            i_ref_target = I_IN_ELECTRICITY;
        }
        else if (i_ref_target < 0.0f)
        {
            i_ref_target = 0.0f; // 防止倒灌或计算异常
        }

        if ((system_state != SYS_STOPPING) && (system_state != SYS_IDLE))
        {
            /* 软启动逻辑 (如果当前是启动状态) */
            if (system_state == SYS_STARTUP)
            {
                /* 软启动完成条件：电压接近目标值且电流稳定 */
                // 1. 让参考电压从当前实际输入电压缓慢爬升到目标电压
                if (v_ref_soft < V_BUS_TARGET)
                {
                    v_ref_soft += 0.05f; // 每 10ms 增加 0.5V
                }
                else if (v_bus > (V_BUS_TARGET * 0.9f) && i_input_ctrl < (I_MAX_LIMIT * 0.5f))
                {
                    system_state = SYS_RUN_CV;
                    DCDC_LogStateChange(system_state, 13U);
                }
                // 2. 使用这个爬升的 v_ref_soft 进行计算
                float voltage_error = v_ref_soft - v_bus;
                i_ref_target = PID_Compute(&voltage_loop, voltage_error, true);
            }

            /* 模式切换逻辑：
             * 条件1：电流需求达到限值 或
             * 条件2：实际电流已达限值 或
             * 条件3：启动过程中电流过大
             */
            else if (i_ref_target >= I_IN_ELECTRICITY || i_input_ctrl >= I_IN_ELECTRICITY)
            {
                /* 切换到恒流模式 */
                system_state = SYS_RUN_CC;
                DCDC_LogStateChange(system_state, 14U);
                i_ref_target = I_IN_ELECTRICITY;

                /* 积分钳位：防止积分饱和 (图片要求) */
                PID_ClampIntegral(&voltage_loop, I_IN_ELECTRICITY); // gaipwm
            }
            else
            {
                /* 保持在恒压模式 */
                system_state = SYS_RUN_CV;
                DCDC_LogStateChange(system_state, 13U);

                /* 限流退出时，如果误差小，允许重新积分 */
                if (fabs(voltage_error) < V_ERR_THRESHOLD)
                {
                    // 积分器已自动启用
                }
            }
        }
    }

current_loop_section:

    /* ========== 4. 电流内环 (1kHz) ========== */
    if (++current_loop_counter >= CURRENT_LOOP_DIV)
    {
        current_loop_counter = 0;

        /* ----- 4.1 分段式斜率控制 ----- */
        float delta_current = i_ref_target - i_ref_ramped;

        if (system_state == SYS_STOPPING)
        {
            // if (delta_current < 0.0f)

            {
                if (delta_current < -STOP_SLOPE_CURRENT)
                {
                    i_ref_ramped -= STOP_SLOPE_CURRENT;
                    duty_cyclexx = i_ref_ramped;
                }
                else
                {
                    i_ref_ramped += delta_current;
                }
            }
        }
        else
        {
            if (delta_current > 0.0f)
            {
                /* 上升斜率：2A/s (较慢，保护膜电极) */
                if (delta_current > SLEW_UP)
                {
                    i_ref_ramped += SLEW_UP;
                }
                else
                {
                    i_ref_ramped += delta_current;
                }
            }
            else
            {

                /* 下降斜率：10A/s (较快，快速响应) */
                if (delta_current < -SLEW_DOWN)
                {
                    i_ref_ramped -= SLEW_DOWN;
                }
                else
                {
                    i_ref_ramped += delta_current; // delta_current为负
                }
            }
        }

        /* 确保斜坡值在合理范围内 */
        if (i_ref_ramped < 0.0f)
            i_ref_ramped = 0.0f;
        if (i_ref_ramped > I_MAX_LIMIT)
            i_ref_ramped = I_MAX_LIMIT;

        /* ----- 4.2 自适应前馈计算 ----- */
        /* 基础前馈：D_ff = 1 - (V_in / V_out)   前馈 (Feedforward) */

        float duty_ff = DUTY_MIN;

        // 关键点：软启动时，前馈要跟随 v_ref_soft 爬升
        float current_v_target = (system_state == SYS_STARTUP) ? v_ref_soft : V_BUS_TARGET;

        if (current_v_target > (v_input + 1.0f)) // 只有目标大于输入时才计算前馈（防除以0或负值）
        {
            duty_ff = 1.0f - (v_input / current_v_target);
        }
        else
        {
            duty_ff = DUTY_MIN; // 如果目标还没爬过输入电压，给个最小占空比就行
        }

        // 在 15V 工况下，临界点在 3.4A 左右。
        // 我们设定进入 DCM 阈值为 3.0A，退出为 4.0A，留出滞回空间防止切跳。
        if (i_input_ctrl < 3.0f && duty_cycle < (duty_ff + 0.01f))
        {
            g_sys_data.is_dcm = true;
        }
        else if (i_input_ctrl > 4.0f)
        {
            g_sys_data.is_dcm = false;
        }

        /* 电压跌落补偿：检测输入电压变化率 */
        float v_input_change = v_input - v_in_previous;
        v_in_previous = v_input;

        /* 增强前馈：基础前馈 + 动态补偿 */
        duty_ff += VOLT_DROP_COMP * v_input_change;

        /* 前馈限幅 */
        if (duty_ff > DUTY_MAX)
            duty_ff = DUTY_MAX;
        if (duty_ff < DUTY_MIN)
            duty_ff = DUTY_MIN;

        gDcmVoltageTrimDbg = 0.0f; /* 每个电流环周期先清零，非DCM或未过压时日志显示0，避免误读上一周期残值。 */
        gDcmOverVoltageDbg = 0.0f; /* 每个电流环周期先清零，只有DCM非停机分支才记录本周期超目标电压。 */
        gDcmCorrectionDbg = 0.0f;  /* 每个电流环周期先清零，只有DCM分支才记录电流参考修正量。 */

        if (g_sys_data.is_dcm)
        {
            /* 【DCM 模式】：15V 高升压比适配 */
            // 在 15V 升压下，电压环输出的修正系数需要根据 15/48 的增益微调
            // 修正项 = 目标功率需求 * DCM 增益系数
            float dcm_correction = i_ref_ramped * 0.004f;
            gDcmCorrectionDbg = dcm_correction; /* 记录本周期DCM电流参考修正量，便于和过压扣减量对比。 */

            /* 修正点：停机时，前馈 duty_ff 必须随斜坡 i_ref_ramped 同步萎缩 */
            if (system_state == SYS_STOPPING)
            {
                // 利用 i_ref_ramped 从当前值降到 0 的过程，把 duty_ff 压低
                // 这里的 1.0f 是你的 STOP_CURRENT_MIN，保证斜坡接近 0 时占空比也接近 0
                duty_cycle = (duty_ff * (i_ref_ramped / STOP_CURRENT_MIN)) + dcm_correction;
            }
            else
            {
                float dcmVoltageTrim = 0.0f;                     /* DCM电压修正量：只在输出高于目标时扣减占空比，默认不修正。 */
                float dcmOverVoltage = v_bus - current_v_target; /* 输出超目标电压：大于0表示输出已经高于当前目标，需要减少输入能量。 */
                gDcmOverVoltageDbg = dcmOverVoltage;             /* 记录本周期输出超目标电压，负值说明输出仍低于目标。 */

                if (dcmOverVoltage > DCDC_DCM_OV_DEADBAND_V) /* 只有超过死区才处理，避免ADC噪声或小波动频繁影响duty。 */
                {
                    dcmVoltageTrim = dcmOverVoltage * DCDC_DCM_OV_TRIM_KP; /* 按超出的电压比例降低duty，超得越多，扣得越多。 */

                    if (dcmVoltageTrim > DCDC_DCM_OV_TRIM_MAX) /* 限制本次最大扣减量，防止过压较大时一次性把duty拉得太低。 */
                    {
                        dcmVoltageTrim = DCDC_DCM_OV_TRIM_MAX; /* 修正量封顶，保证控制动作小步、可观察、可回退。 */
                    }
                }

                gDcmVoltageTrimDbg = dcmVoltageTrim;                    /* 记录本周期实际扣减的duty，日志按10000倍输出。 */
                duty_cycle = duty_ff + dcm_correction - dcmVoltageTrim; /* 保留原前馈和电流修正，但输出高于目标时主动扣一点duty。 */
            }

            // duty_cycle = duty_ff + dcm_correction;

            // 保持 PID 积分同步：强制同步到当前的修正值，防止切回 CCM 时电压突降
            current_loop.integral = dcm_correction;
        }
        else
        {
            /* ----- 4.3 电流环反馈控制 ----- */
            float current_error = i_ref_ramped - i_input_ctrl;

            /* 电流环积分始终启用，但有限幅 */
            float duty_fb = PID_Compute(&current_loop, current_error, true);

            /* ----- 4.4 占空比合成 ----- */
            ff = duty_ff; // debug看
            fb = duty_fb;
            /* 修正点：CCM 模式合成逻辑 */
            if (system_state == SYS_STOPPING)
            {
                // 强制让占空比随斜坡衰减，打破前馈的“保底”效应
                // 否则 duty_ff 始终约为 0.68，电流根本减不下来
                duty_cycle = (duty_ff + duty_fb) * (i_ref_ramped / I_IN_ELECTRICITY);
            }
            else
            {
                duty_cycle = duty_ff + duty_fb;
            }
            // duty_cycle = duty_ff + duty_fb;
        }

        if (system_state != SYS_STARTUP)
        {
            static float duty_previous = 0.45f; // 初始值建议设为启动时的占空比 //0.68

            float duty_delta = 0.0002f; // 步进限幅：10kHz频率 0.0001f
            // 根据不同状态设置不同的步进速度
            if (system_state == SYS_STARTUP)
            {
                duty_delta = 0.00005f; // 开机时极慢，像丝绸一样滑进去，防止过冲
            }
            else if (system_state == SYS_STOPPING)
            {
                duty_delta = 0.001f; // 关机时放开限制，允许快速卸载电流保护 MOS
            }

            float duty_step = duty_cycle - duty_previous;

            /* 2. 变化率平滑限幅逻辑 */
            if (duty_step > duty_delta)
            {
                duty_cycle = duty_previous + duty_delta;
            }
            else if (duty_step < -duty_delta)
            {
                duty_cycle = duty_previous - duty_delta;
            }

            /* 3. 更新记录，用于下一次运行比较 */
            duty_previous = duty_cycle;
        }

        /* ----- 4.5 占空比限幅 ----- */
        if (duty_cycle > DUTY_MAX)
        {
            duty_cycle = DUTY_MAX;

            /* 前馈饱和时，限制电流环积分 */
            if (current_loop.integral > 0)
            {
                current_loop.integral *= 0.95f; // 缓慢释放
            }
        }
        else if (duty_cycle < DUTY_MIN)
        {
            duty_cycle = DUTY_MIN;

            /* 占空比过低时，限制电流环积分 */
            if (current_loop.integral < 0)
            {
                current_loop.integral *= 0.95f; // 缓慢释放
            }
        }

        /* ----- 4.6 PWM更新 ----- */
        if (system_state == SYS_IDLE)
        {
            /* 待机状态：关闭PWM */
            PWM_Disable();
        }
        else if (system_state == SYS_STOPPING && i_ref_ramped <= 1.0f)
        {
            /* 停止完成：电流已降到0，关闭PWM */
            DCDC_Stop();
        }
        else
        {
            // 设置PWM占空比
            duty_cycle1x = duty_cycle;
            __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, duty_cycle * 279.0f);
            /* LEB现在由输入电流突高检测触发，不在每次PWM更新后强制消隐，避免控制用电流长期冻结 */
        }
    }
}
/************************************************************
 *                     系统初始化函数
 ************************************************************/
/**
 * @brief DCDC控制系统初始化
 */
void DCDC_System_Init(void)
{
    /* 复位所有变量 */
    system_state = SYS_IDLE;
    DCDC_LogStateChange(system_state, 10U);
    volt_loop_counter = 0;
    current_loop_counter = 0;

    i_ref_target = 0.0f;
    i_ref_ramped = 0.0f;
    v_in_previous = 0.0f;
    skip_cnt = 0U;
    leb_last_i_input = 0.0f;
    leb_i_input_ready = false;
    duty_cycle = 0.0f;
    duty_cycle1x = 0;
    duty_cyclexx = 0;
    PID_ResetIntegral(&voltage_loop);
    PID_ResetIntegral(&current_loop);

    /* 默认进入待机状态 */
    PWM_Disable();
}

/**
 * @brief 启动DCDC转换器
 * @note 执行软启动过程
 */

void DCDC_Start(void)
{
    if (system_state == SYS_IDLE)
    {

        /* 软启动初始化 */
        i_ref_ramped = 0.0f;

        i_ref_target = I_IN_ELECTRICITY * 0.1f; // 从10%限流开始
        debug_step = 0;
        /* 重置积分器 */
        PID_ResetIntegral(&voltage_loop);
        PID_ResetIntegral(&current_loop);

        ADC_Process_DCDC_FastData();
        v_ref_soft = DCDC_Voltage_IN;
        v_in_previous = DCDC_Voltage_IN;
        skip_cnt = 0U;
        leb_last_i_input = DCDC_Current_IN;
        leb_i_input_ready = true;

        system_state = SYS_STARTUP;
        DCDC_LogStateChange(system_state, 11U);
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);

        HAL_TIM_Base_Start_IT(&htim5);
    }
}

void DCDC_SoftStop(void)
{
    if (system_state != SYS_IDLE && system_state != SYS_STOPPING)
    {
        system_state = SYS_STOPPING;
        DCDC_LogStateChange(system_state, 12U);
        debug_step |= 0x4000;

        /* 设置停止目标电流为0 */
        // i_ref_target = 0.0f;

        /* 重置积分器 */
        // PID_ResetIntegral(&voltage_loop);
        // PID_ResetIntegral(&current_loop);
    }
}

/**
 * @brief 停止DCDC转换器
 */
void DCDC_Stop(void)
{
    system_state = SYS_IDLE;
    DCDC_LogStateChange(system_state, 10U);
    PWM_Disable();
    PID_ResetIntegral(&voltage_loop);
    PID_ResetIntegral(&current_loop);
    i_ref_target = 0.0f;
    skip_cnt = 0U;
    leb_last_i_input = 0.0f;
    leb_i_input_ready = false;
    duty_cycle = 0.0f;
}

/**
 * @brief DCDC低频调试日志任务。
 * @param 无。
 * @return 无。
 * @note 该函数由系统100ms任务调用，内部限制为500ms打印一次；禁止放入DCDC_Control_ISR()，避免SWO输出影响10kHz闭环控制。
 */
void DCDC_DebugLogTask_100ms(void)
{
#if (SWO_LOG_DCDC_SNAPSHOT_ENABLE != 0U)
    static uint32_t lastLogTick = 0U; /* 上一次DCDC快照打印时间，用于把100ms调用降频到500ms输出。 */
    uint32_t nowTick = HAL_GetTick();

    /* 低频节流：现场只需要看趋势，不允许高频刷屏拖慢系统。 */
    if ((nowTick - lastLogTick) < DCDC_DEBUG_LOG_INTERVAL_MS)
    {
        return;
    }
    lastLogTick = nowTick;

    /* 输入/输出主电气量，统一放大10倍输出，便于SWO文本里直接看0.1单位。 */
    SWO_LogEventI32("DCDC",
                    "vin10",
                    (int32_t)(DCDC_Voltage_IN * 10.0f),
                    (int32_t)(DCDC_Current_IN * 10.0f),
                    (int32_t)(DCDC_Voltage_OUT * 10.0f));

    /* 闭环参考和最终占空比：用于判断电压环、电流斜坡、PWM输出是否一致。 */
    SWO_LogEventI32("DCDC",
                    "ref10",
                    (int32_t)(i_ref_target * 10.0f),
                    (int32_t)(i_ref_ramped * 10.0f),
                    (int32_t)(duty_cycle1x * 10000.0f));

    /* 前馈/反馈和LEB状态：用于判断当前是否被采样尖峰或反馈项影响。 */
    SWO_LogEventI32("DCDC",
                    "pid10k",
                    (int32_t)(ff * 10000.0f),
                    (int32_t)(fb * 10000.0f),
                    (int32_t)skip_cnt);

    /* DCM轻载过压修正量：trim/dcm_correction按10000倍输出，overV按10倍输出，便于判断降duty是否生效。 */
    SWO_LogEventI32("DCDC",
                    "dcm10k",
                    (int32_t)(gDcmVoltageTrimDbg * 10000.0f),
                    (int32_t)(gDcmOverVoltageDbg * 10.0f),
                    (int32_t)(gDcmCorrectionDbg * 10000.0f));

    /* 状态和故障码：用于和系统状态机、保护链日志对齐。 */
    SWO_LogEventI32("DCDC",
                    "state",
                    (int32_t)system_state,
                    (int32_t)g_sys_data.is_dcm,
                    (int32_t)g_sys_data.error_code);
#endif
}

/**
 * @brief PID控制器计算
 * @param pid PID控制器结构体指针
 * @param error 当前误差
 * @param enable_integral 是否允许积分 (用于积分分离)
 * @return PID输出值
 */
static float PID_Compute(PID_Controller_t *pid, float error, bool enable_integral)
{
    /* 比例项 */
    float proportional = pid->Kp * error;

    /* 积分项 (带积分分离) */
    if (enable_integral)
    {
        pid->integral += pid->Ki * error;

        /* 抗饱和限幅 */
        if (pid->integral > pid->integral_max)
        {
            pid->integral = pid->integral_max;
        }
        else if (pid->integral < pid->integral_min)
        {
            pid->integral = pid->integral_min;
        }
    }

    /* 输出 = 比例 + 积分 */
    pid->out = proportional + pid->integral;

    return pid->out;
}

/**
 * @brief PID积分项复位
 */
static void PID_ResetIntegral(PID_Controller_t *pid)
{
    pid->integral = 0.0f;
}

/**
 * @brief PID积分项钳位到指定值
 */
static void PID_ClampIntegral(PID_Controller_t *pid, float clamp_value)
{
    //  pid->integral = clamp_value;
    // 如果当前积分值已经超过了我们要限制的“天花板”
    if (pid->integral > clamp_value)
    {
        pid->integral = clamp_value; // 强行拉回到天花板
    }
    // 如果积分值小于天花板，则不做任何操作，允许它在下方自由累积
}

/**
 * @brief 紧急关断 DCDC 并重置控制参数
 * 使用 static inline 确保在 10kHz 中断中执行速度最快
 */
static inline void DCDC_ForceShutdown(DCDC_Error_t err)
{
    SWO_LOG_DCDC_EVENT("force_shutdown", (uint32_t)err, (uint32_t)system_state, (uint32_t)g_sys_data.error_code);
    // 1. 硬件层：立即停止 PWM 输出
    PWM_Disable();

    // 2. 数据层：同步状态给全局结构体
    g_sys_data.error_code = err;
    g_sys_data.is_running = false;
    g_sys_data.enable_cmd = false; // 强制要求主循环重新使能才能启动

    // 3. 算法层：清空 PID 积分项，防止重启时产生大幅超调（积分饱和）
    PID_ResetIntegral(&voltage_loop);
    PID_ResetIntegral(&current_loop);

    // 4. 系统层：切换局部状态机（如果有的话）
    system_state = SYS_IDLE;
    DCDC_LogStateChange(system_state, 10U);
}

void PWM_Disable()
{
    //  HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_3);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);
}
