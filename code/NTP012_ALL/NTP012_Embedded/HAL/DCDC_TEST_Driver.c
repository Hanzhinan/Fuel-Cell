#include "DCDC_TEST_Driver.h"
#include "swo_log.h"

/**
 * @file DCDC_TEST_Driver.c
 * @brief DCDC底层升压控制实现，包含软启动、CV/CC切换、DCM轻载修正、PWM输出和内部硬保护。
 * @details
 * 1. DCDC_System_Init() 上电初始化控制变量和PWM输出状态。
 * 2. DCDC_SetTargets() 接收外部目标电压和输入限流请求，内部再做限幅和变化率限制。
 * 3. DCDC_Start() 在外部允许启动后进入软启动，由 DCDC_Control_ISR() 在10kHz定时中断内闭环控制。
 * 4. DCDC_SoftStop() 用于按斜率退出，DCDC_Stop() 用于立即关闭PWM并复位控制量。
 * 5. DCDC_DebugLogTask_100ms() 只能由低频任务调用，内部500ms输出一次SWO快照，禁止放入10kHz中断。
 * @note 本文件直接驱动PWM和DCDC功率级，任何控制参数修改都必须先小功率验证，避免过压、过流或烧板。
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

#define DCDC_DEFAULT_TARGET_VOLTAGE_V 48.0f                                /* DCDC默认目标电压：外部未写入有效目标时使用该值，不代表允许的最高充电电压。 */
#define DCDC_TARGET_VOLTAGE_MIN_V 30.0f                                    /* DCDC目标电压下限：外部请求低于该值时按本板安全下限处理，避免误写过低目标。 */
#define DCDC_TARGET_VOLTAGE_MAX_V 54.0f                                    /* DCDC目标电压上限：用于锂电充电目标电压，外部请求超过该值时按54V限幅。 */
#define DCDC_BUS_OV_MARGIN_V 8.0f                                          /* DCDC输出过压保护余量：相对目标电压上限预留8V，当前过压阈值为54V+8V=62V。 */
#define V_BUS_TARGET DCDC_DEFAULT_TARGET_VOLTAGE_V                         /* 历史默认目标电压别名：保留用于兼容旧注释/旧逻辑，运行目标以gDcdcTargetVoltage为准。 */
#define V_BUS_MAX_LINIT (DCDC_TARGET_VOLTAGE_MAX_V + DCDC_BUS_OV_MARGIN_V) /* DCDC输出过压保护阈值：超过该值连续计数后触发DCDC_ERR_OVER_V。 */
#define V_IN_MAX_LIMIT 15.0f                                               // 未用
#define V_IN_MIN_LIMIT 12.0f
#define I_MAX_LIMIT 14.0f                                                                     // 最大输入电流
#define I_CRITICAL_LIMIT 20.0f                                                                // 尖峰电流
#define DCDC_LEB_CURRENT_SPIKE_DELTA_A 3.0f                                                   /* LEB电流尖峰判断阈值：当前输入电流比上一可信值突高超过该值时，认为可能采到MOS开关噪声 */
#define DCDC_LEB_HOLD_MAX_TICKS 2U                                                            /* LEB最多连续保持2个10kHz控制周期，避免真实电流上升时被长期隐藏 */
#define DCDC_DEBUG_LOG_INTERVAL_MS 500U                                                       /* DCDC调试快照打印周期：由100ms低频任务调用，实际500ms输出一次，避免影响10kHz控制中断 */
#define DCDC_DCM_OV_DEADBAND_V 0.5f                                                           /* DCM输出过压修正死区：输出只高出目标0.5V以内不降duty，避免轻微ADC抖动导致占空比来回跳。 */
#define DCDC_DCM_OV_TRIM_KP 0.12f                                                             /* DCM输出过压快速修正比例：输出每高1V，先尝试降低0.12 duty，用于快速压住轻载过压。 */
#define DCDC_DCM_OV_TRIM_MAX 0.16f                                                            /* DCM输出过压快速修正上限：单次最多降低0.16 duty；0.18实测会触发过流，先固定为安全基线。 */
#define DCDC_DCM_OV_SLOW_TRIM_START_V 1.0f                                                    /* DCM慢速修正启动阈值：输出持续高于目标1V以上，才允许额外慢慢降低有效duty。 */
#define DCDC_DCM_OV_SLOW_TRIM_I_REF_MAX_A 0.5f                                                /* DCM慢速修正电流参考门限：电压环仍明显要电流时不继续扣duty，降低过流风险。 */
#define DCDC_DCM_OV_SLOW_TRIM_MAX 0.0f                                                        /* DCM慢速修正最大值：当前先关闭慢速累加修正，避免和启动瞬态问题混在一起。 */
#define DCDC_DCM_OV_SLOW_TRIM_UP_STEP 0.000002f                                               /* DCM慢速修正上升步进：10kHz下约每秒增加0.02 duty，避免突然降duty触发过流。 */
#define DCDC_DCM_OV_SLOW_TRIM_DOWN_STEP 0.00002f                                              /* DCM慢速修正释放步进：负载加重或电压回落时更快释放，避免输出掉压。 */
#define DCDC_PFM_OV_ENTER_V 2.0f                                                              /* PFM进入阈值：极轻载下输出高于目标2V开始跳脉冲，提前减少突然减载后的补能量。 */
#define DCDC_PFM_OV_EXIT_V 1.0f                                                               /* PFM退出阈值：输出回落到目标+1V以内恢复连续PWM，给进入/退出留滞回避免频繁抖动。 */
#define DCDC_PFM_HARD_OV_ENTER_V 5.0f                                                         /* 硬PFM进入阈值：输出高于目标5V时连续关闭PWM，避免极轻载下一拍PWM仍把电压推向过压保护。 */
#define DCDC_PFM_HARD_OV_EXIT_V 2.0f                                                          /* 硬PFM退出阈值：输出回落到目标+2V以内退出连续关断，随后交给普通PFM继续平滑恢复。 */
#define DCDC_PFM_I_REF_MAX_A 0.3f                                                             /* PFM电流参考门限：只有电压环和电流斜坡几乎不再要电流时，才认为连续PWM最小能量过大。 */
#define DCDC_PFM_TRIM_NEAR_MAX_DUTY 0.01f                                                     /* PFM启用前提：DCM快速trim距离上限小于0.01 duty时，说明继续扣duty已经接近极限。 */
#define DCDC_PFM_SKIP_TICKS 2U                                                                /* PFM跳脉冲周期数：先跳过2个10kHz控制周期再打一拍，保守降低极轻载平均输入能量。 */
#define DCDC_DUTY_SLEW_STARTUP 0.00005f                                                       /* 启动阶段duty限速步进：10kHz下约每秒增加0.5 duty，用于抑制带载启动电流冲击。 */
#define DCDC_DUTY_SLEW_RUN_UP 0.0002f                                                         /* 运行阶段duty上升限速步进：负载加重时慢慢加能量，降低输入过流风险。 */
#define DCDC_DUTY_SLEW_RUN_DOWN 0.001f                                                        /* 运行阶段duty下降限速步进：负载突然变轻时更快减能量，降低输出过压风险。 */
#define DCDC_DUTY_SLEW_STOP 0.001f                                                            /* 停止阶段duty限速步进：停机时允许更快卸载，减少关断过程的功率级应力。 */
#define DCDC_OV_FAST_DROP_START_V 2.0f                                                        /* 输出快速过压降流阈值：输出高于当前目标2V时，不等电压环慢慢处理，直接快降输入电流参考。 */
#define DCDC_OV_FAST_DROP_A_PER_S 100.0f                                                      /* 输出快速过压降流斜率：减载瞬间按100A/s降低电流参考，优先压住输出过冲。 */
#define DCDC_OV_FAST_DROP_STEP (DCDC_OV_FAST_DROP_A_PER_S / ISR_FREQ * CURRENT_LOOP_DIV)      /* 电流环单次快速降流步进：随ISR频率和电流环分频自动换算。 */
#define DCDC_UV_FAST_RISE_START_V 2.0f                                                        /* 输出快速欠压升流阈值：输出低于当前目标2V时，允许更快提高输入电流参考，减少加载掉压。 */
#define DCDC_UV_FAST_RISE_MARGIN_A 0.3f                                                       /* 输出欠压快速升流余量：输入电流距离限流值至少0.3A时才加速，避免贴着限流继续猛拉电源。 */
#define DCDC_UV_FAST_RISE_A_PER_S 20.0f                                                       /* 输出快速欠压升流斜率：加载瞬间按20A/s提高电流参考，先保守验证掉压改善效果。 */
#define DCDC_UV_FAST_RISE_STEP (DCDC_UV_FAST_RISE_A_PER_S / ISR_FREQ * CURRENT_LOOP_DIV)      /* 电流环单次快速升流步进：随ISR频率和电流环分频自动换算。 */
#define DCDC_TARGET_VOLTAGE_SLEW_V_PER_S 10.0f                                                /* DCDC运行目标电压变化率：运行中目标每秒最多变化10V，避免48V到30V一步跳变。 */
#define DCDC_TARGET_VOLTAGE_SLEW_STEP (DCDC_TARGET_VOLTAGE_SLEW_V_PER_S / ISR_FREQ)           /* 10kHz中断内单周期目标电压变化步进。 */
#define DCDC_INPUT_CURRENT_LIMIT_MIN_A 1.0f                                                   /* DCDC输入限流下限：外部TargetCurrent低于该值时按本板安全下限处理。 */
#define DCDC_INPUT_CURRENT_LIMIT_MAX_A I_MAX_LIMIT                                            /* DCDC输入限流上限：运行限流不超过当前软件最大输入电流限制。 */
#define DCDC_INPUT_CURRENT_LIMIT_SLEW_A_PER_S 2.0f                                            /* DCDC输入限流变化率：运行中限流每秒最多变化2A，避免输入功率目标突变。 */
#define DCDC_INPUT_CURRENT_LIMIT_SLEW_STEP (DCDC_INPUT_CURRENT_LIMIT_SLEW_A_PER_S / ISR_FREQ) /* 10kHz中断内单周期输入限流变化步进。 */
#define DCDC_STARTUP_INPUT_POWER_LIMIT_W 160.0f                                               /* DCDC启动输入功率限制：按54V/23Ω最重启动负载加约20%裕量估算，启动阶段先限制输入功率，运行稳定后再放开到外部限流。 */
#define DCDC_STARTUP_POWER_CALC_MIN_V 1.0f                                                    /* DCDC启动功率限流计算最小输入电压：避免输入电压异常接近0时发生除0或算出无效大电流。 */
#define DCDC_TARGET_UNSET_EPSILON 0.1f                                                        /* 外部目标未初始化判断阈值：TargetVoltage/TargetCurrent接近0时保持当前运行目标。 */
#define ILOOP_INTEGRAL_MAX 0.15f                                                              // 电流环积分最大限幅_未用

float gDcdcTargetVoltage = DCDC_DEFAULT_TARGET_VOLTAGE_V;                          /* DCDC运行目标电压：外部请求经过限幅和斜率限制后同步到该值，控制环统一使用该值。 */
float gDcdcInputCurrentLimit = 8.0f;                                               /* DCDC输入电流运行限值：后续由外部TargetCurrent限幅后同步，用于输入恒流和限流判断。 */
static volatile float gDcdcRequestedTargetVoltage = DCDC_DEFAULT_TARGET_VOLTAGE_V; /* DCDC外部请求目标电压：由DCDC_SetTargets()写入，ISR内再限幅和斜坡同步到运行目标。 */
static volatile float gDcdcRequestedInputCurrentLimit = 8.0f;                      /* DCDC外部请求输入限流：由DCDC_SetTargets()写入，避免外部直接改控制环运行限值。 */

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
#define SLEW_UP_PER_CYCLE (2.0f / ISR_FREQ)    // 2A/s = 0.00002A/周期
#define SLEW_DOWN_PER_CYCLE (10.0f / ISR_FREQ) // 电流参考下降斜率：负载快速减小时按10A/s降低，减少输出电压过冲

/* 电流环执行周期对应的斜率增量 */
#define SLEW_UP (SLEW_UP_PER_CYCLE * CURRENT_LOOP_DIV)     // 0.00004A/电流环周期
#define SLEW_DOWN (SLEW_DOWN_PER_CYCLE * CURRENT_LOOP_DIV) // 电流环单次下降步进，随CURRENT_LOOP_DIV自动换算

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
static float i_ref_target = 0.0f;      // 电压环输出的目标电流
static float i_ref_ramped = 0.0f;      // 经过斜率限制后的目标电流
static float v_in_previous = 0.0f;     // 前次输入电压 (用于跌落补偿)
static float duty_cycle = 0.0f;        // 当前占空比
static float gDutyPrevious = DUTY_MIN; /* duty限速上一周期输出值：启动/停止时复位到最小占空比，避免从旧占空比突跳。 */

static void PID_ResetIntegral(PID_Controller_t *pid);
static void PID_ClampIntegral(PID_Controller_t *pid, float clamp_value);
static float PID_Compute(PID_Controller_t *pid, float error, bool enable_integral);
/* 对外部目标做上下限保护，避免上位机或寄存器误写超出本板安全范围。 */
static float DCDC_ClampTargetValue(float value, float minValue, float maxValue);
/* 对运行目标做斜率限制，避免目标电压或输入限流在运行中阶跃。 */
static float DCDC_SlewTargetValue(float currentValue, float targetValue, float step);
/* 计算启动阶段有效输入限流，避免启动时直接按外部10A限流猛拉输入功率。 */
static float DCDC_GetStartupInputCurrentLimit(float inputVoltage);
/* 从DCDC外部请求目标同步内部运行目标，启动前可立即同步，运行中按斜率同步。 */
static void DCDC_UpdateRunTargets(bool allowImmediate);
extern void update_system_data(void);
static SystemState_t dcdc_log_last_state = SYS_IDLE;

/**
 * @brief 对DCDC外部目标值做上下限保护。
 * @param value 需要限幅的目标值，单位由调用方决定。
 * @param minValue 允许的最小值。
 * @param maxValue 允许的最大值。
 * @retval 限幅后的目标值。
 * @note 只做简单边界保护，不改变目标变化速度；用于避免上位机或寄存器误写超出本板安全范围。
 */
static float DCDC_ClampTargetValue(float value, float minValue, float maxValue)
{
    float clampedValue = value;

    /* 外部目标先进入本板安全边界，后续控制环只使用边界内的值。 */
    if (clampedValue < minValue)
    {
        clampedValue = minValue;
    }
    else if (clampedValue > maxValue)
    {
        clampedValue = maxValue;
    }
    else
    {
        /* 目标已经在安全范围内，不需要额外处理。 */
    }

    return clampedValue;
}

/**
 * @brief 按固定斜率让运行目标跟随外部目标。
 * @param currentValue 当前DCDC内部运行目标。
 * @param targetValue 外部请求目标经过限幅后的值。
 * @param step 单次允许变化量，通常由每秒斜率除以ISR频率得到。
 * @retval 本次更新后的DCDC内部运行目标。
 * @note 用于防止48V直接切到30V、或30V直接切到48V时，电压环目标阶跃过大导致过冲或掉压。
 */
static float DCDC_SlewTargetValue(float currentValue, float targetValue, float step)
{
    float nextValue = currentValue;
    float deltaValue = targetValue - currentValue;

    /* 外部目标比当前值高很多时，每个控制周期只允许上升一个固定步长。 */
    if (deltaValue > step)
    {
        nextValue = currentValue + step;
    }
    /* 外部目标比当前值低很多时，每个控制周期只允许下降一个固定步长。 */
    else if (deltaValue < (-step))
    {
        nextValue = currentValue - step;
    }
    else
    {
        /* 目标差值已经小于单步变化量，直接贴合目标避免长期留下微小误差。 */
        nextValue = targetValue;
    }

    return nextValue;
}

/**
 * @brief 计算启动阶段实际允许使用的输入限流。
 * @param inputVoltage 当前DCDC输入电压，单位V。
 * @retval 启动阶段有效输入限流，单位A。
 * @note 启动阶段按输入功率限制换算电流，再与外部TargetCurrent取较小值；这样用户设置10A仍保留为运行目标，但启动瞬间不会直接按10A拉功率级。
 */
static float DCDC_GetStartupInputCurrentLimit(float inputVoltage)
{
    float startupCurrentLimit = gDcdcInputCurrentLimit;
    float voltageForCalc = inputVoltage;

    /* 输入电压异常偏低时不直接参与除法，避免算出过大的启动电流上限。 */
    if (voltageForCalc < DCDC_STARTUP_POWER_CALC_MIN_V)
    {
        voltageForCalc = DCDC_STARTUP_POWER_CALC_MIN_V;
    }

    startupCurrentLimit = DCDC_STARTUP_INPUT_POWER_LIMIT_W / voltageForCalc;

    /* 启动限流不能超过外部设置值，避免用户设置小电流时被功率限制反向放大。 */
    if (startupCurrentLimit > gDcdcInputCurrentLimit)
    {
        startupCurrentLimit = gDcdcInputCurrentLimit;
    }

    /* 保留最低限流边界，避免输入电压很高时启动限流被算得过小导致无法爬升。 */
    if (startupCurrentLimit < DCDC_INPUT_CURRENT_LIMIT_MIN_A)
    {
        startupCurrentLimit = DCDC_INPUT_CURRENT_LIMIT_MIN_A;
    }

    return startupCurrentLimit;
}

/**
 * @brief 从DCDC外部请求目标同步内部运行目标。
 * @param allowImmediate true表示立即同步，false表示按斜率缓慢同步。
 * @retval 无。
 * @note 启动前允许立即接收请求目标；运行中必须按斜率变化，避免上位机大跨度改目标造成电压环阶跃。
 */
static void DCDC_UpdateRunTargets(bool allowImmediate)
{
    float requestedVoltage = gDcdcRequestedTargetVoltage;
    float requestedCurrentLimit = gDcdcRequestedInputCurrentLimit;

    /* 请求电压接近0时认为外部还没有写入有效目标，保留DCDC内部默认值，避免上电被0V误覆盖。 */
    if (requestedVoltage > DCDC_TARGET_UNSET_EPSILON)
    {
        float limitedVoltage = DCDC_ClampTargetValue(requestedVoltage,
                                                     DCDC_TARGET_VOLTAGE_MIN_V,
                                                     DCDC_TARGET_VOLTAGE_MAX_V);

        if (allowImmediate)
        {
            gDcdcTargetVoltage = limitedVoltage;
        }
        else
        {
            gDcdcTargetVoltage = DCDC_SlewTargetValue(gDcdcTargetVoltage,
                                                      limitedVoltage,
                                                      DCDC_TARGET_VOLTAGE_SLEW_STEP);
        }
    }

    /* 请求限流接近0时认为外部还没有写入有效限流，继续使用DCDC内部默认限流，避免误写0A导致无法启动。 */
    if (requestedCurrentLimit > DCDC_TARGET_UNSET_EPSILON)
    {
        float limitedCurrentLimit = DCDC_ClampTargetValue(requestedCurrentLimit,
                                                          DCDC_INPUT_CURRENT_LIMIT_MIN_A,
                                                          DCDC_INPUT_CURRENT_LIMIT_MAX_A);

        if (allowImmediate)
        {
            gDcdcInputCurrentLimit = limitedCurrentLimit;
        }
        else
        {
            gDcdcInputCurrentLimit = DCDC_SlewTargetValue(gDcdcInputCurrentLimit,
                                                          limitedCurrentLimit,
                                                          DCDC_INPUT_CURRENT_LIMIT_SLEW_STEP);
        }
    }
}

/**
 * @brief 设置DCDC外部请求目标。
 * @param targetVoltage 请求输出目标电压，单位V。
 * @param inputCurrentLimit 请求输入限流目标，单位A。
 * @retval 无。
 * @note 本函数只接收请求值，不直接改变控制环运行目标；真正使用前会由DCDC_UpdateRunTargets()做限幅和变化率限制。
 */
void DCDC_SetTargets(float targetVoltage, float inputCurrentLimit)
{
#if (SWO_LOG_DCDC_SNAPSHOT_ENABLE != 0U)
    /* 目标写入事件只在外部设置时打印，便于确认UI/Modbus写入是否真的进入DCDC驱动入口。 */
    SWO_LogEventI32("DCDC",
                    "setT10",
                    (int32_t)(targetVoltage * 10.0f),
                    (int32_t)(inputCurrentLimit * 10.0f),
                    (int32_t)system_state);
#endif

    /* 外部入口只更新请求值，避免上位机写寄存器时直接造成控制目标阶跃。 */
    gDcdcRequestedTargetVoltage = targetVoltage;
    gDcdcRequestedInputCurrentLimit = inputCurrentLimit;
}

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
static uint8_t skip_cnt = 0U;            /* LEB电流样本保持计数：只影响控制用电流，不跳过整个DCDC ISR */
static float leb_last_i_input = 0.0f;    /* 上一次可信输入电流，LEB期间供电流环和模式判断使用 */
static bool leb_i_input_ready = false;   /* 可信输入电流是否已经初始化，避免第一次采样被误判为尖峰 */
static float gDcmVoltageTrimDbg = 0.0f;  /* DCM输出过压扣减duty调试值，500ms SWO快照读取，禁止在10kHz中断内直接打印。 */
static float gDcmOverVoltageDbg = 0.0f;  /* DCM输出高于目标的电压差调试值，单位V，用于判断过压修正是否触发。 */
static float gDcmCorrectionDbg = 0.0f;   /* DCM电流参考补偿duty调试值，用于和过压扣减量一起判断最终duty来源。 */
static float gDcmSlowVoltageTrim = 0.0f; /* DCM慢速降duty修正量：只在轻载持续过压时累加，用于避免一次性大幅扣duty导致过流。 */
static bool gDcdcPfmActive = false;      /* PFM跳脉冲状态：极轻载且连续PWM最小能量仍过大时置位，用于临时降低平均输入能量。 */
static bool gDcdcPfmHardActive = false;  /* 硬PFM状态：过压更高时连续关闭PWM，避免普通PFM打一拍仍继续给输出电容补能量。 */
static uint8_t gDcdcPfmSkipTicks = 0U;   /* PFM跳脉冲计数：记录当前已经连续跳过多少个PWM周期，达到上限后允许打一拍PWM。 */
static float gDcdcPfmOverVoltageDbg = 0.0f; /* PFM触发判断用的输出过压量，单位V，供低频SWO日志确认PFM是否按预期介入。 */
static float v_ref_soft = 0.0f;          // 软启动实时目标电压
float ff = 0.0f, fb = 0.0f;              // 前馈
uint16_t debug_step = 0;
float duty_cyclexx = 0.0f;
float duty_cycle1x = 0.0f;

/**
 * @brief DCDC控制中断服务程序。
 * @param 无。
 * @retval 无。
 * @note 由10kHz定时中断周期调用，内部完成保护判断、软启动、CV/CC控制、DCM修正和PWM占空比更新；禁止在本函数内做阻塞打印。
 */
void DCDC_Control_ISR(void)
{
    float v_input = 0.0f;      /* 输入电压，单位V */
    float i_input = 0.0f;      /* ADC原始输入电流，单位A，硬保护仍然使用该值 */
    float i_input_ctrl = 0.0f; /* LEB处理后的控制用输入电流，只给电流环/模式判断使用 */
    float v_bus = 0.0f;        /* 母线输出电压，单位V */

    /* ========== 1. 高速采样 (必须最先执行) ========== */
    ADC_Process_DCDC_FastData();

    /* 运行中同步外部目标：上位机大跨度改目标时，内部目标按斜率跟随，避免控制目标突跳。 */
    DCDC_UpdateRunTargets(false);

    v_input = DCDC_Voltage_IN; // 输入电压 (电堆电压)
    i_input = DCDC_Current_IN; // 输入电流
    v_bus = DCDC_Voltage_OUT;  // 母线输出电压
    i_input_ctrl = i_input;
    float effectiveInputCurrentLimit = (system_state == SYS_STARTUP)
                                           ? DCDC_GetStartupInputCurrentLimit(v_input)
                                           : gDcdcInputCurrentLimit; /* 启动阶段使用按输入功率换算的安全限流，运行后恢复外部设置的输入限流。 */

    /* LEB只处理控制用电流：MOS开关尖峰通常表现为输入电流突高，硬过流保护仍使用原始i_input */
    if (system_state == SYS_IDLE)
    {
        skip_cnt = 0U;
        leb_last_i_input = i_input;
        leb_i_input_ready = false;
        gDcdcPfmActive = false;        /* 待机时禁止保留PFM跳脉冲状态，避免下次启动继承轻载过压抑制动作。 */
        gDcdcPfmHardActive = false;    /* 待机时退出硬PFM，保证重新启动不会继承连续关PWM状态。 */
        gDcdcPfmSkipTicks = 0U;        /* 待机时清零PFM计数，保证重新启动后从连续PWM软启动流程开始。 */
        gDcdcPfmOverVoltageDbg = 0.0f; /* 待机时清零PFM调试量，避免SWO日志误读上一次运行残留。 */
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
            // if (i_input <= STOP_CURRENT_MIN && v_bus <= gDcdcTargetVoltage)
            if (i_input <= STOP_CURRENT_MIN && v_bus <= (v_input + 5.0f))
            {
                /* 电流已降到阈值以下，完全停止 */
                DCDC_Stop();

                return;
            }
            goto current_loop_section;
        }

        /* 计算电压误差 */
        float voltage_error = gDcdcTargetVoltage - v_bus;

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
        PID_ClampIntegral(&voltage_loop, effectiveInputCurrentLimit); // gai2

        if (i_ref_target > effectiveInputCurrentLimit)
        {
            i_ref_target = effectiveInputCurrentLimit;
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
                if (v_ref_soft < gDcdcTargetVoltage)
                {
                    v_ref_soft += 0.05f; // 每 10ms 增加 0.5V
                    if (v_ref_soft > gDcdcTargetVoltage)
                    {
                        v_ref_soft = gDcdcTargetVoltage;
                    }
                }
                else if (v_bus > (gDcdcTargetVoltage * 0.9f) && i_input_ctrl < (I_MAX_LIMIT * 0.5f))
                {
                    system_state = SYS_RUN_CV;
                    DCDC_LogStateChange(system_state, 13U);
                }
                // 2. 使用这个爬升的 v_ref_soft 进行计算
                float voltage_error = v_ref_soft - v_bus;
                i_ref_target = PID_Compute(&voltage_loop, voltage_error, true);
                PID_ClampIntegral(&voltage_loop, effectiveInputCurrentLimit);

                if (i_ref_target > effectiveInputCurrentLimit)
                {
                    /* 启动阶段即使用户设置10A，也先按输入功率限制电压环目标，降低软启动过压风险。 */
                    i_ref_target = effectiveInputCurrentLimit;
                }
                else if (i_ref_target < 0.0f)
                {
                    i_ref_target = 0.0f;
                }
                else
                {
                    /* 电压环目标已经在启动安全限流范围内，不需要额外处理。 */
                }
            }

            /* 模式切换逻辑：
             * 条件1：电流需求达到限值 或
             * 条件2：实际电流已达限值 或
             * 条件3：启动过程中电流过大
             */
            else if (i_ref_target >= effectiveInputCurrentLimit || i_input_ctrl >= effectiveInputCurrentLimit)
            {
                /* 切换到恒流模式 */
                system_state = SYS_RUN_CC;
                DCDC_LogStateChange(system_state, 14U);
                i_ref_target = effectiveInputCurrentLimit;

                /* 积分钳位：防止积分饱和 (图片要求) */
                PID_ClampIntegral(&voltage_loop, effectiveInputCurrentLimit); // gaipwm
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
        float rampVoltageTarget = (system_state == SYS_STARTUP) ? v_ref_soft : gDcdcTargetVoltage; /* 电流斜坡使用的当前目标：启动时跟随软启动目标，运行时使用动态输出目标。 */
        float rampOverVoltage = v_bus - rampVoltageTarget;                                         /* 输出超过当前目标的电压差：用于减载瞬间快速降低输入电流参考。 */
        float rampUnderVoltage = rampVoltageTarget - v_bus;                                        /* 输出低于当前目标的电压差：用于加载瞬间快速提高输入电流参考。 */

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
        else if ((rampOverVoltage > DCDC_OV_FAST_DROP_START_V) && (i_ref_ramped > 0.0f))
        {
            /* 负载快速变轻时，电压环和普通下降斜率可能来不及把输入功率降下来；此处直接快降i_ref_ramped，优先避免输出过压。 */
            if (i_ref_ramped > DCDC_OV_FAST_DROP_STEP)
            {
                i_ref_ramped -= DCDC_OV_FAST_DROP_STEP;
            }
            else
            {
                i_ref_ramped = 0.0f;
            }
        }
        else
        {
            if (delta_current > 0.0f)
            {
                float slewUpStep = SLEW_UP; /* 默认使用普通升流斜率，只有确认欠压且输入电流还有余量时才临时加快。 */

                if ((rampUnderVoltage > DCDC_UV_FAST_RISE_START_V) &&
                    (i_input_ctrl < (effectiveInputCurrentLimit - DCDC_UV_FAST_RISE_MARGIN_A)))
                {
                    /* 负载快速加重时，普通2A/s升流太慢会导致输出掉压；此处只加快追赶i_ref_target，不越过电压环目标。 */
                    slewUpStep = DCDC_UV_FAST_RISE_STEP;
                }

                /* 升流斜率：正常按2A/s保护输入侧，输出明显欠压时临时加快，减少负载快切掉压。 */
                if (delta_current > slewUpStep)
                {
                    i_ref_ramped += slewUpStep;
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
        if (i_ref_ramped > effectiveInputCurrentLimit)
            i_ref_ramped = effectiveInputCurrentLimit;

        /* ----- 4.2 自适应前馈计算 ----- */
        /* 基础前馈：D_ff = 1 - (V_in / V_out)   前馈 (Feedforward) */

        float duty_ff = DUTY_MIN;

        // 关键点：软启动时，前馈要跟随 v_ref_soft 爬升
        float current_v_target = (system_state == SYS_STARTUP) ? v_ref_soft : gDcdcTargetVoltage;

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
                gDcmSlowVoltageTrim = 0.0f; /* 停机过程不保留轻载慢速扣减，避免下次启动继承旧的低duty状态。 */
                // 利用 i_ref_ramped 从当前值降到 0 的过程，把 duty_ff 压低
                // 这里的 1.0f 是你的 STOP_CURRENT_MIN，保证斜坡接近 0 时占空比也接近 0
                duty_cycle = (duty_ff * (i_ref_ramped / STOP_CURRENT_MIN)) + dcm_correction;
            }
            else
            {
                float dcmVoltageTrim = 0.0f;                     /* DCM电压修正量：只在输出高于目标时扣减占空比，默认不修正。 */
                float dcmOverVoltage = v_bus - current_v_target; /* 输出超目标电压：大于0表示输出已经高于当前目标，需要减少输入能量。 */
                float dcmTotalVoltageTrim = 0.0f;                /* DCM总扣减量：快速过压修正和慢速轻载修正相加后统一参与duty计算。 */
                bool dcmSlowTrimAllowed = ((system_state == SYS_RUN_CV) &&
                                           (g_sys_data.is_dcm == true) &&
                                           (i_ref_target <= DCDC_DCM_OV_SLOW_TRIM_I_REF_MAX_A) &&
                                           (i_ref_ramped <= DCDC_DCM_OV_SLOW_TRIM_I_REF_MAX_A)); /* 只有稳定进入恒压、确认为DCM且电压环/电流斜坡几乎不再要电流时，才允许慢速降duty，避免启动阶段误介入。 */
                gDcmOverVoltageDbg = dcmOverVoltage;                                             /* 记录本周期输出超目标电压，负值说明输出仍低于目标。 */

                if (dcmOverVoltage > DCDC_DCM_OV_DEADBAND_V) /* 只有超过死区才处理，避免ADC噪声或小波动频繁影响duty。 */
                {
                    dcmVoltageTrim = dcmOverVoltage * DCDC_DCM_OV_TRIM_KP; /* 按超出的电压比例降低duty，超得越多，扣得越多。 */

                    if (dcmVoltageTrim > DCDC_DCM_OV_TRIM_MAX) /* 限制本次最大扣减量，防止过压较大时一次性把duty拉得太低。 */
                    {
                        dcmVoltageTrim = DCDC_DCM_OV_TRIM_MAX; /* 修正量封顶，保证控制动作小步、可观察、可回退。 */
                    }
                }

                if ((dcmOverVoltage > DCDC_DCM_OV_SLOW_TRIM_START_V) && dcmSlowTrimAllowed)
                {
                    /* 持续轻载过压时，说明快速trim已经不够；慢慢追加扣减，避免像直接把MAX调到0.18那样冲击电流环。 */
                    gDcmSlowVoltageTrim += DCDC_DCM_OV_SLOW_TRIM_UP_STEP;

                    if (gDcmSlowVoltageTrim > DCDC_DCM_OV_SLOW_TRIM_MAX)
                    {
                        /* 慢速修正只做小范围验证，封顶后不再继续降duty，避免轻载调参扩散成新的过流风险。 */
                        gDcmSlowVoltageTrim = DCDC_DCM_OV_SLOW_TRIM_MAX;
                    }
                }
                else if ((dcmOverVoltage < DCDC_DCM_OV_DEADBAND_V) || (!dcmSlowTrimAllowed))
                {
                    /* 电压已经回到死区，或者电压环重新需要电流时，释放慢速扣减，避免负载加重后输出被压低。 */
                    if (gDcmSlowVoltageTrim > DCDC_DCM_OV_SLOW_TRIM_DOWN_STEP)
                    {
                        gDcmSlowVoltageTrim -= DCDC_DCM_OV_SLOW_TRIM_DOWN_STEP;
                    }
                    else
                    {
                        gDcmSlowVoltageTrim = 0.0f;
                    }
                }

                dcmTotalVoltageTrim = dcmVoltageTrim + gDcmSlowVoltageTrim;
                gDcmVoltageTrimDbg = dcmVoltageTrim;                         /* 记录本周期实际扣减的duty，日志按10000倍输出。 */
                duty_cycle = duty_ff + dcm_correction - dcmTotalVoltageTrim; /* 保留原前馈和电流修正，持续轻载过压时额外慢慢降低有效duty。 */
            }

            // duty_cycle = duty_ff + dcm_correction;

            // 保持 PID 积分同步：强制同步到当前的修正值，防止切回 CCM 时电压突降
            current_loop.integral = dcm_correction;
        }
        else
        {
            gDcmSlowVoltageTrim = 0.0f; /* 退出DCM后立即清零慢速扣减，CCM由电流环闭环控制，不沿用轻载修正量。 */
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
                duty_cycle = (duty_ff + duty_fb) * (i_ref_ramped / gDcdcInputCurrentLimit);
            }
            else
            {
                duty_cycle = duty_ff + duty_fb;
            }
            // duty_cycle = duty_ff + duty_fb;
        }

        if (system_state == SYS_IDLE)
        {
            gDutyPrevious = DUTY_MIN; /* 待机时预置下一次启动的限速起点，避免继承上次运行的高占空比。 */
        }
        else
        {
            float dutyUpDelta = DCDC_DUTY_SLEW_RUN_UP;     /* duty上升限速：默认按运行态加能量速度处理。 */
            float dutyDownDelta = DCDC_DUTY_SLEW_RUN_DOWN; /* duty下降限速：默认按运行态卸载速度处理。 */
            float dutyStep = 0.0f;                         /* 本周期期望duty相对上一周期的变化量，用于做斜率限制。 */

            if (system_state == SYS_STARTUP)
            {
                dutyUpDelta = DCDC_DUTY_SLEW_STARTUP; /* 启动时加duty最慢，降低带载启动输入电流冲击。 */
                dutyDownDelta = DUTY_MAX;             /* 启动时降duty不再慢限速，避免DCM过压反馈被限速挡住。 */
            }
            else if (system_state == SYS_STOPPING)
            {
                dutyUpDelta = DCDC_DUTY_SLEW_STOP;   /* 停机过程通常不需要加duty，保留同一限速值避免异常突变。 */
                dutyDownDelta = DCDC_DUTY_SLEW_STOP; /* 停机时允许更快降低duty，避免关断过程拖太久。 */
            }

            dutyStep = duty_cycle - gDutyPrevious;

            /* 状态相关限速：运行态区分加能量和减能量，负载突降时允许更快降低duty以抑制过压。 */
            if (dutyStep > dutyUpDelta)
            {
                duty_cycle = gDutyPrevious + dutyUpDelta;
            }
            else if (dutyStep < -dutyDownDelta)
            {
                duty_cycle = gDutyPrevious - dutyDownDelta;
            }

            gDutyPrevious = duty_cycle; /* 记录限速后的duty，下一次中断从这个实际控制值继续平滑变化。 */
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
            float pfmOverVoltage = v_bus - current_v_target; /* PFM判断用输出过压量：只关心输出已经高于当前目标多少。 */
            bool pfmAllowed = ((system_state == SYS_RUN_CV) &&
                               (g_sys_data.is_dcm == true) &&
                               (i_ref_ramped <= DCDC_PFM_I_REF_MAX_A) &&
                               (gDcmVoltageTrimDbg >= (DCDC_DCM_OV_TRIM_MAX - DCDC_PFM_TRIM_NEAR_MAX_DUTY))); /* 只有恒压、DCM、几乎不要电流且trim接近上限时，才允许跳脉冲兜底。 */
            gDcdcPfmOverVoltageDbg = pfmOverVoltage; /* 记录PFM判断电压，方便现场确认PFM是否只在极轻载过压时介入。 */

            if ((pfmAllowed == true) && (pfmOverVoltage >= DCDC_PFM_HARD_OV_ENTER_V))
            {
                gDcdcPfmHardActive = true; /* 输出已经明显高于目标时，普通PFM打一拍仍可能补能量过多，先进入连续关PWM兜底。 */
                gDcdcPfmActive = true;     /* 硬PFM属于PFM兜底的一种，保持active置位，方便日志和普通PFM状态衔接。 */
                gDcdcPfmSkipTicks = 0U;    /* 进入硬PFM时清零普通跳脉冲计数，退出后重新从关断周期开始。 */
            }
            else if ((pfmAllowed == false) || (pfmOverVoltage <= DCDC_PFM_HARD_OV_EXIT_V))
            {
                gDcdcPfmHardActive = false; /* 电压回到硬PFM退出区间后，不再连续关PWM，交给普通PFM或正常PWM继续控制。 */
            }
            else
            {
                /* 硬PFM滞回区间保持原状态，避免输出在目标+5V附近反复进出连续关断。 */
            }

            if (gDcdcPfmHardActive == true)
            {
                duty_cycle1x = 0.0f; /* 硬PFM期间完全停止本周期PWM输出，优先等待输出电容通过负载自然放电。 */
                __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0U);
            }
            else if ((pfmAllowed == true) && (pfmOverVoltage >= DCDC_PFM_OV_ENTER_V))
            {
                gDcdcPfmActive = true; /* 连续PWM最小能量仍导致输出偏高，进入PFM以降低平均输入能量。 */
            }
            else if ((pfmAllowed == false) || (pfmOverVoltage <= DCDC_PFM_OV_EXIT_V))
            {
                gDcdcPfmActive = false; /* 负载加重、电流参考恢复或电压回落后，立即退出PFM恢复正常闭环PWM。 */
                gDcdcPfmSkipTicks = 0U; /* 退出PFM时清零计数，避免下次进入时从旧的跳脉冲位置继续。 */
            }
            else
            {
                /* 位于进入/退出滞回区间时保持原PFM状态，避免输出在阈值附近来回抖动。 */
            }

            if (gDcdcPfmHardActive == true)
            {
                /* 硬PFM已经在上方写0占空比，本分支只用于跳过普通PFM打一拍逻辑。 */
            }
            else if (gDcdcPfmActive == true)
            {
                if (gDcdcPfmSkipTicks < DCDC_PFM_SKIP_TICKS)
                {
                    gDcdcPfmSkipTicks++;
                    duty_cycle1x = 0.0f; /* 跳过本周期PWM，日志中显示0 duty，便于确认PFM实际发生。 */
                    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0U);
                }
                else
                {
                    gDcdcPfmSkipTicks = 0U; /* 跳过指定周期后打一拍PWM，避免极轻载下输出完全断能导致明显掉压。 */
                    duty_cycle1x = duty_cycle;
                    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, duty_cycle * 279.0f);
                }
            }
            else
            {
                // 设置PWM占空比
                duty_cycle1x = duty_cycle;
                __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, duty_cycle * 279.0f);
            }
            /* LEB现在由输入电流突高检测触发，不在每次PWM更新后强制消隐，避免控制用电流长期冻结 */
        }
    }
}
/************************************************************
 *                     系统初始化函数
 ************************************************************/
/**
 * @brief DCDC控制系统初始化。
 * @param 无。
 * @retval 无。
 * @note 上电或系统初始化阶段调用一次，用于复位状态机、控制环积分、LEB采样状态、DCM慢速修正和PWM输出。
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
    gDcmSlowVoltageTrim = 0.0f;  /* 初始化时清除DCM慢速扣减，保证每次上电从已知占空比状态开始。 */
    gDcdcPfmActive = false;      /* 初始化时退出PFM，避免上电后误跳脉冲影响软启动爬升。 */
    gDcdcPfmHardActive = false;  /* 初始化时退出硬PFM，避免上电后误保持连续关PWM状态。 */
    gDcdcPfmSkipTicks = 0U;      /* 初始化时清零PFM跳脉冲计数，保证首次进入PFM时节拍可预测。 */
    gDcdcPfmOverVoltageDbg = 0.0f; /* 初始化时清零PFM过压观察量，避免日志显示旧数据。 */
    gDutyPrevious = DUTY_MIN;    /* 初始化时复位duty限速记忆值，保证首次启动从最小占空比开始。 */
    DCDC_UpdateRunTargets(true); /* 初始化阶段立即接收外部有效目标；如果外部还未写入，则保留DCDC默认目标。 */
    duty_cycle = 0.0f;
    duty_cycle1x = 0;
    duty_cyclexx = 0;
    PID_ResetIntegral(&voltage_loop);
    PID_ResetIntegral(&current_loop);

    /* 默认进入待机状态 */
    PWM_Disable();
}

/**
 * @brief 启动DCDC转换器。
 * @param 无。
 * @retval 无。
 * @note 仅在SYS_IDLE状态有效；调用后进入SYS_STARTUP，由DCDC_Control_ISR()按10kHz节拍执行软启动和duty限速。
 */

void DCDC_Start(void)
{
    if (system_state == SYS_IDLE)
    {

        /* 软启动初始化 */
        g_sys_data.error_code = DCDC_OK; /* 新一轮启动已被接受，先清除DCDC内部旧故障，避免上一次保护结果污染本次UI和日志诊断。 */
        i_ref_ramped = 0.0f;

        DCDC_UpdateRunTargets(true); /* 启动前立即同步一次目标，保证软启动从当前上位机设置值开始爬坡。 */
        ADC_Process_DCDC_FastData(); /* 启动限流按当前输入电压换算，先刷新一次ADC，避免使用上一次运行残留采样。 */
        i_ref_target = DCDC_GetStartupInputCurrentLimit(DCDC_Voltage_IN) * 0.1f; // 从10%启动安全限流开始
        debug_step = 0;
        /* 重置积分器 */
        PID_ResetIntegral(&voltage_loop);
        PID_ResetIntegral(&current_loop);

        v_ref_soft = DCDC_Voltage_IN;
        v_in_previous = DCDC_Voltage_IN;
        skip_cnt = 0U;
        leb_last_i_input = DCDC_Current_IN;
        leb_i_input_ready = true;
        gDcmSlowVoltageTrim = 0.0f; /* 每次启动前清除上一次轻载修正，避免旧值影响软启动爬升。 */
        gDcdcPfmActive = false;     /* 启动阶段禁止继承PFM状态，PFM只允许运行态极轻载过压时介入。 */
        gDcdcPfmHardActive = false; /* 启动阶段禁止继承硬PFM状态，避免刚启动就连续关闭PWM导致无法升压。 */
        gDcdcPfmSkipTicks = 0U;     /* 启动前清零PFM计数，避免一上电就跳过PWM导致启动失败。 */
        gDcdcPfmOverVoltageDbg = 0.0f; /* 启动前清零PFM调试量，便于区分本次运行是否真正触发PFM。 */
        gDutyPrevious = DUTY_MIN;   /* 每次启动前复位duty限速起点，避免从上次运行占空比突跳。 */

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
 * @brief 停止DCDC转换器。
 * @param 无。
 * @retval 无。
 * @note 立即关闭PWM并复位控制状态；用于保护关断或软停完成后的最终停机，不做延时等待。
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
    gDcmSlowVoltageTrim = 0.0f; /* 停止后清除DCM慢速扣减，避免重新启动时继承轻载运行残留。 */
    gDcdcPfmActive = false;     /* 停止后退出PFM，保护关断或软停完成后不再保留跳脉冲状态。 */
    gDcdcPfmHardActive = false; /* 停止后退出硬PFM，保证下一次启动不会继承连续关PWM状态。 */
    gDcdcPfmSkipTicks = 0U;     /* 停止后清零PFM计数，保证下一次启动从确定状态开始。 */
    gDcdcPfmOverVoltageDbg = 0.0f; /* 停止后清零PFM观察量，避免SWO日志显示停机前的过压差。 */
    gDutyPrevious = DUTY_MIN;   /* 停止后复位duty限速记忆值，确保下次启动重新平滑爬升。 */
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

    /* 目标电压链路快照：req为外部请求，run为DCDC运行目标，soft为启动软目标，全部按0.1V输出。 */
    SWO_LogEventI32("DCDC",
                    "tgt10",
                    (int32_t)(gDcdcRequestedTargetVoltage * 10.0f),
                    (int32_t)(gDcdcTargetVoltage * 10.0f),
                    (int32_t)(v_ref_soft * 10.0f));

    /* 输入限流链路快照：req为外部请求限流，run为DCDC运行限流，err为DCDC内部故障码。 */
    SWO_LogEventI32("DCDC",
                    "lim10",
                    (int32_t)(gDcdcRequestedInputCurrentLimit * 10.0f),
                    (int32_t)(gDcdcInputCurrentLimit * 10.0f),
                    (int32_t)g_sys_data.error_code);

    if (system_state == SYS_STARTUP)
    {
        /* 启动限流快照：eff为启动有效限流，vin为当前输入电压，tar为电压环目标电流，全部按0.1单位输出。 */
        SWO_LogEventI32("DCDC",
                        "stLim10",
                        (int32_t)(DCDC_GetStartupInputCurrentLimit(DCDC_Voltage_IN) * 10.0f),
                        (int32_t)(DCDC_Voltage_IN * 10.0f),
                        (int32_t)(i_ref_target * 10.0f));
    }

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

    /* DCM慢速修正观察量：slow为慢速扣减，total为快速+慢速扣减，用于判断轻载是否被进一步压住。 */
    SWO_LogEventI32("DCDC",
                    "dcmSlow10k",
                    (int32_t)(gDcmSlowVoltageTrim * 10000.0f),
                    (int32_t)((gDcmVoltageTrimDbg + gDcmSlowVoltageTrim) * 10000.0f),
                    (int32_t)g_sys_data.is_dcm);

    /* PFM跳脉冲状态：active表示当前是否进入跳脉冲，skip为已跳过周期数，overV按0.1V输出用于判断触发阈值。 */
    SWO_LogEventI32("DCDC",
                    "pfm",
                    (int32_t)gDcdcPfmActive,
                    (int32_t)gDcdcPfmSkipTicks,
                    (int32_t)(gDcdcPfmOverVoltageDbg * 10.0f));

    /* 硬PFM状态：hard=1表示高过压连续关PWM，active保留普通PFM总状态，overV按0.1V输出。 */
    SWO_LogEventI32("DCDC",
                    "pfmHard",
                    (int32_t)gDcdcPfmHardActive,
                    (int32_t)gDcdcPfmActive,
                    (int32_t)(gDcdcPfmOverVoltageDbg * 10.0f));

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
