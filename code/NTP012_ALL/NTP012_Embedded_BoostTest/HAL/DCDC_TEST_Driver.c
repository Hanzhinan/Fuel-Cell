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
/* 清零DCDC内部保护连续计数，保证启动、停机和强关断边界不继承上一次保护判断。 */
static void DCDC_ResetProtectionCounters(void);
#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
/* 更新 ADC3 相位扫描状态：只调整 TIM3_CH4 触发比较值，不影响 TIM3_CH3 DCDC 主PWM输出。 */
static void DCDC_UpdateAdc3PhaseScan(uint32_t nowTick);
#endif

/************************************************************
 *                     物理参数与限制
 ************************************************************/
/* 控制参数 */
#define V_ERR_THRESHOLD 2.0f /* 电压环积分分离阈值：输出电压误差过大时暂停积分，避免启动或大扰动时积分累积过多。 */
#define VOLT_DROP_COMP 0.05f /* 输入电压变化前馈补偿系数：输入电压变化时微调前馈 duty，减小输入扰动对输出的影响。 */
#define DUTY_MAX 0.75f       /* DCDC duty 最大限幅：控制输出超过 0.75 时钳位，避免占空比过高。 */
#define DUTY_MIN 0.05f       /* DCDC duty 最小限幅：控制输出低于 0.05 时钳位，保证启动和限速逻辑有明确下限。 */
#define DCDC_PWM_COMPARE_TICKS_FROM_DUTY(dutyValue) ((uint32_t)((dutyValue) * (float)__HAL_TIM_GET_AUTORELOAD(&htim3))) /* PWM比较值换算：从TIM3当前ARR读取周期，避免在DCDC控制里写死CubeMX生成的279。 */

#define DCDC_DEFAULT_TARGET_VOLTAGE_V 32.0f                                /* DCDC默认目标电压：外部未写入有效目标时使用该值，不代表允许的最高充电电压。 */
#define DCDC_TARGET_VOLTAGE_MIN_V 30.0f                                    /* DCDC目标电压下限：外部请求低于该值时按本板安全下限处理，避免误写过低目标。 */
#define DCDC_TARGET_VOLTAGE_MAX_V 54.0f                                    /* DCDC目标电压上限：用于锂电充电目标电压，外部请求超过该值时按54V限幅。 */
#define DCDC_BUS_OV_MARGIN_V 8.0f                                          /* DCDC输出过压保护余量：相对目标电压上限预留8V，当前过压阈值为54V+8V=62V。 */
#define V_BUS_TARGET DCDC_DEFAULT_TARGET_VOLTAGE_V                         /* 历史默认目标电压别名：保留用于兼容旧注释/旧逻辑，运行目标以gDcdcTargetVoltage为准。 */
#define V_BUS_MAX_LINIT (DCDC_TARGET_VOLTAGE_MAX_V + DCDC_BUS_OV_MARGIN_V) /* DCDC输出过压保护阈值：超过该值连续计数后触发DCDC_ERR_OVER_V。 */
#define V_IN_MIN_LIMIT 12.0f                                                                 /* DCDC内部输入硬欠压阈值：低于该值连续去抖后关PWM，只作为最后兜底，不替代外层15.0V/14.5V输入保护。 */
#define I_CRITICAL_LIMIT 20.0f                                                               /* DCDC内部输入硬过流阈值：高于该值连续去抖后关PWM，只作为功率级兜底，不替代外层14A/15A输入保护。 */
#define DCDC_OVER_CURRENT_TRIP_COUNT 15U                                                       /* DCDC输入硬过流去抖计数：计数大于本值触发，10kHz下约16拍=1.6ms。 */
#define DCDC_OVER_VOLTAGE_TRIP_COUNT 15U                                                       /* DCDC输出硬过压去抖计数：计数大于本值触发，10kHz下约16拍=1.6ms。 */
#define DCDC_INPUT_UNDERVOLTAGE_TRIP_COUNT 50U                                                 /* DCDC输入硬欠压去抖计数：计数大于本值触发，10kHz下约51拍=5.1ms。 */
#define DCDC_LEB_CURRENT_SPIKE_DELTA_A 3.0f                                                   /* LEB电流尖峰判断阈值：当前输入电流比上一可信值突高超过该值时，认为可能采到MOS开关噪声 */
#define DCDC_LEB_HOLD_MAX_TICKS 2U                                                            /* LEB最多连续保持2个10kHz控制周期，避免真实电流上升时被长期隐藏 */
#define DCDC_INPUT_CURRENT_CTRL_FILTER_ALPHA 0.10f                                             /* DCDC控制用输入电流一阶滤波系数：只滤i_input_ctrl，硬过流保护仍使用原始i_input。 */
#define DCDC_DEBUG_LOG_INTERVAL_MS 500U                                                       /* DCDC调试快照打印周期：由100ms低频任务调用，实际500ms输出一次，避免影响10kHz控制中断 */
#define DCDC_ADC3_PHASE_SCAN_COUNT 5U                                                         /* ADC3采样相位扫描点数量：只用于诊断TIM3_CH4触发相位，不改变DCDC主PWM输出。 */
#define DCDC_ADC3_PHASE_SCAN_DWELL_MS 5000U                                                   /* ADC3采样相位单点停留时间：每个相位保留约5秒，便于获得多个500ms统计窗口。 */
#define DCDC_ADC3_PHASE_SCAN_SETTLE_MS 500U                                                   /* ADC3采样相位切换后的丢弃时间：切相位后的首个500ms窗口只看标记，不用于最终判断。 */
#define DCDC_ADC3_PHASE_TICK_0 70U                                                            /* ADC3采样相位点0：TIM3计数到70时触发ADC3，用于靠前相位噪声对比。 */
#define DCDC_ADC3_PHASE_TICK_1 110U                                                           /* ADC3采样相位点1：TIM3计数到110时触发ADC3，用于靠近前半周期中心的噪声对比。 */
#define DCDC_ADC3_PHASE_TICK_2 140U                                                           /* ADC3采样相位点2：TIM3计数到140时触发ADC3，接近当前固定中心相位。 */
#define DCDC_ADC3_PHASE_TICK_3 180U                                                           /* ADC3采样相位点3：TIM3计数到180时触发ADC3，用于靠近后半周期中心的噪声对比。 */
#define DCDC_ADC3_PHASE_TICK_4 220U                                                           /* ADC3采样相位点4：TIM3计数到220时触发ADC3，用于靠后相位噪声对比。 */
#define DCDC_DCM_OV_DEADBAND_V 0.5f                                                           /* DCM输出过压修正死区：输出只高出目标0.5V以内不降duty，避免轻微ADC抖动导致占空比来回跳。 */
#define DCDC_DCM_OV_TRIM_KP 0.12f                                                             /* DCM输出过压快速修正比例：输出每高1V，先尝试降低0.12 duty，用于快速压住轻载过压。 */
#define DCDC_DCM_OV_TRIM_MAX 0.16f                                                            /* DCM输出过压快速修正上限：单次最多降低0.16 duty；0.18实测会触发过流，先固定为安全基线。 */
#define DCDC_DCM_OV_SLOW_TRIM_START_V 1.0f                                                    /* DCM慢速修正启动阈值：输出持续高于目标1V以上，才允许额外慢慢降低有效duty。 */
#define DCDC_DCM_OV_SLOW_TRIM_I_REF_MAX_A 0.5f                                                /* DCM慢速修正电流参考门限：电压环仍明显要电流时不继续扣duty，降低过流风险。 */
#define DCDC_DCM_OV_SLOW_TRIM_MAX 0.0f                                                        /* DCM慢速修正最大值：当前先关闭慢速累加修正，避免和启动瞬态问题混在一起。 */
#define DCDC_DCM_OV_SLOW_TRIM_UP_STEP 0.000002f                                               /* DCM慢速修正上升步进：10kHz下约每秒增加0.02 duty，避免突然降duty触发过流。 */
#define DCDC_DCM_OV_SLOW_TRIM_DOWN_STEP 0.00002f                                              /* DCM慢速修正释放步进：负载加重或电压回落时更快释放，避免输出掉压。 */
#define DCDC_PFM_OV_ENTER_V 1.0f                                                              /* PFM进入阈值：极轻载下输出高于目标1V开始跳脉冲，把54V目标轻载电压从58V附近压向55V附近。 */
#define DCDC_PFM_OV_EXIT_V 0.5f                                                               /* PFM退出阈值：输出回落到目标+0.5V以内恢复连续PWM，保留0.5V滞回避免频繁抖动。 */
#define DCDC_PFM_HARD_OV_ENTER_V 2.0f                                                         /* 硬PFM进入阈值：输出高于目标2V时连续关闭PWM，降低1000Ω极轻载长期停在目标+2.7V附近的风险。 */
#define DCDC_PFM_HARD_OV_EXIT_V 0.8f                                                          /* 硬PFM退出阈值：输出回落到目标+0.8V以内退出连续关断，保留滞回避免硬PFM在阈值附近抖动。 */
#define DCDC_PFM_I_REF_MAX_A 0.3f                                                             /* PFM电流参考门限：只有电压环和电流斜坡几乎不再要电流时，才认为连续PWM最小能量过大。 */
#define DCDC_PFM_TRIM_NEAR_MAX_DUTY 0.01f                                                     /* PFM启用前提：DCM快速trim距离上限小于0.01 duty时，说明继续扣duty已经接近极限。 */
#define DCDC_PFM_SKIP_TICKS 2U                                                                /* PFM跳脉冲周期数：先跳过2个10kHz控制周期再打一拍，保守降低极轻载平均输入能量。 */
#define DCDC_DCM_ENTER_CURRENT_A 3.0f                                                         /* DCM进入电流阈值：控制用输入电流低于该值且duty接近前馈值时，认为可能进入轻载断续模式。 */
#define DCDC_DCM_EXIT_CURRENT_A 4.0f                                                          /* DCM退出电流阈值：控制用输入电流高于该值时退出DCM，形成1A滞回避免模式来回跳。 */
#define DCDC_DCM_DUTY_FF_MARGIN 0.01f                                                         /* DCM进入duty余量：当前duty只比前馈duty高0.01以内才允许进入DCM，避免重载拉升阶段误判。 */
#define DCDC_DCM_FORCE_CCM_I_REF_A 3.5f                                                       /* DCM强制退出电流参考阈值：欠压且已经明显需要输入电流时，不再停留在近似开环DCM。 */
#define DCDC_DCM_FORCE_CCM_UNDERVOLTAGE_V 2.0f                                                /* DCM强制退出欠压阈值：输出低于目标超过2V时，交给CCM电流环继续拉升。 */
#define DCDC_DUTY_SLEW_STARTUP 0.00005f                                                       /* 启动阶段duty限速步进：10kHz下约每秒增加0.5 duty，用于抑制带载启动电流冲击。 */
#define DCDC_DUTY_SLEW_RUN_UP 0.0002f                                                         /* 运行阶段duty上升限速步进：负载加重时慢慢加能量，降低输入过流风险。 */
#define DCDC_DUTY_SLEW_RUN_DOWN 0.001f                                                        /* 运行阶段duty下降限速步进：负载突然变轻时更快减能量，降低输出过压风险。 */
#define DCDC_DUTY_SLEW_STOP 0.001f                                                            /* 停止阶段duty限速步进：停机时允许更快卸载，减少关断过程的功率级应力。 */
#define DCDC_OV_FAST_DROP_START_V 1.0f                                                        /* 输出快速过压降流阈值：输出高于当前目标1V时提前介入，减少20Ω重载切30Ω轻载时的过冲。 */
#define DCDC_OV_FAST_DROP_A_PER_S 300.0f                                                      /* 输出快速过压降流斜率：减载瞬间按300A/s降低电流参考，优先压住输入限流附近的卸载过冲。 */
#define DCDC_OV_FAST_DROP_STEP (DCDC_OV_FAST_DROP_A_PER_S / ISR_FREQ * CURRENT_LOOP_DIV)      /* 电流环单次快速降流步进：随ISR频率和电流环分频自动换算。 */
#define DCDC_UV_FAST_RISE_START_V 2.0f                                                        /* 输出快速欠压升流阈值：输出低于当前目标2V时，允许更快提高输入电流参考，减少加载掉压。 */
#define DCDC_UV_FAST_RISE_MARGIN_A 0.3f                                                       /* 输出欠压快速升流余量：输入电流距离限流值至少0.3A时才加速，避免贴着限流继续猛拉电源。 */
#define DCDC_UV_FAST_RISE_A_PER_S 50.0f                                                       /* 输出快速欠压升流斜率：加载瞬间按50A/s提高电流参考，缩短130Ω切30Ω时的欠压恢复时间。 */
#define DCDC_UV_FAST_RISE_STEP (DCDC_UV_FAST_RISE_A_PER_S / ISR_FREQ * CURRENT_LOOP_DIV)      /* 电流环单次快速升流步进：随ISR频率和电流环分频自动换算。 */
#define DCDC_TARGET_VOLTAGE_SLEW_V_PER_S 10.0f                                                /* DCDC运行目标电压变化率：运行中目标每秒最多变化10V，避免48V到30V一步跳变。 */
#define DCDC_TARGET_VOLTAGE_SLEW_STEP (DCDC_TARGET_VOLTAGE_SLEW_V_PER_S / ISR_FREQ)           /* 10kHz中断内单周期目标电压变化步进。 */
#define DCDC_INPUT_CURRENT_LIMIT_MIN_A 1.0f                                                   /* DCDC输入限流下限：外部TargetCurrent低于该值时按本板安全下限处理。 */
#define DCDC_INPUT_CURRENT_LIMIT_MAX_A I_MAX_LIMIT                                            /* DCDC输入限流上限：运行限流不超过当前软件最大输入电流限制。 */
#define DCDC_INPUT_CURRENT_LIMIT_SLEW_A_PER_S 2.0f                                            /* DCDC输入限流变化率：运行中限流每秒最多变化2A，避免输入功率目标突变。 */
#define DCDC_INPUT_CURRENT_LIMIT_SLEW_STEP (DCDC_INPUT_CURRENT_LIMIT_SLEW_A_PER_S / ISR_FREQ) /* 10kHz中断内单周期输入限流变化步进。 */
#define DCDC_STARTUP_INPUT_POWER_INITIAL_W 24.0f                                              /* DCDC启动输入功率初始保险值：上电堆时先按约48V*0.5A的输出功率量级起步，避免启动瞬间拉垮反应模块。 */
#define DCDC_STARTUP_INPUT_POWER_MAX_W 160.0f                                                 /* DCDC启动输入功率最大封顶值：只表示启动阶段最多允许拿到该输入功率，不表示启动必须按该功率供能。 */
#define DCDC_STARTUP_INPUT_CURRENT_MIN_A 0.2f                                                 /* DCDC启动输入限流下限：只用于启动功率换算，避免沿用运行1A下限导致高Vin时突破24W保险功率。 */
#define DCDC_STARTUP_INPUT_POWER_RAMP_W_PER_S 20.0f                                           /* DCDC启动输入功率放开斜率：输入电压稳定时每秒最多增加20W，避免从24W直接跳到160W。 */
#define DCDC_STARTUP_INPUT_POWER_RAMP_STEP (DCDC_STARTUP_INPUT_POWER_RAMP_W_PER_S / ISR_FREQ) /* 10kHz中断内单周期启动功率放开步进。 */
#define DCDC_STARTUP_INPUT_POWER_FAST_RAMP_W_PER_S 60.0f                                      /* DCDC启动输入功率快速放开斜率：输出明显追不上软目标且Vin健康时使用，解决23Ω重载直接启动卡在低压。 */
#define DCDC_STARTUP_INPUT_POWER_FAST_RAMP_STEP (DCDC_STARTUP_INPUT_POWER_FAST_RAMP_W_PER_S / ISR_FREQ) /* 10kHz中断内单周期启动功率快速放开步进。 */
#define DCDC_STARTUP_INPUT_POWER_REDUCE_W_PER_S 40.0f                                         /* DCDC启动输入功率回退斜率：输入电压明显下跌时更快降低启动功率上限，优先保护电堆输入。 */
#define DCDC_STARTUP_INPUT_POWER_REDUCE_STEP (DCDC_STARTUP_INPUT_POWER_REDUCE_W_PER_S / ISR_FREQ) /* 10kHz中断内单周期启动功率回退步进。 */
#define DCDC_STARTUP_VIN_FAST_RAMP_MIN_V 18.0f                                                /* DCDC启动快速放开Vin门槛：Vin高于文档额定工作区上沿且输出欠压明显时，说明电堆仍有余量，可以加快启动功率释放。 */
#define DCDC_STARTUP_VIN_RAMP_MIN_V 15.5f                                                     /* DCDC启动普通放开Vin门槛：Vin仍处于15V~18V额定工作区内时允许20W/s放开；低于该值先保持，避免逼近文档下限。 */
#define DCDC_STARTUP_VIN_REDUCE_V 15.0f                                                       /* DCDC启动功率回退Vin门槛：Vin低于文档额定工作电压下限时主动回退启动功率上限，避免继续拉低电堆。 */
#define DCDC_STARTUP_FAST_RAMP_UNDERVOLTAGE_V 3.0f                                           /* DCDC启动快速放开欠压门槛：输出低于软目标超过3V且Vin健康时，加快释放启动功率。 */
#define DCDC_STARTUP_POWER_CALC_MIN_V 1.0f                                                    /* DCDC启动功率限流计算最小输入电压：避免输入电压异常接近0时发生除0或算出无效大电流。 */
#define DCDC_STARTUP_CV_READY_MARGIN_V 1.0f                                                   /* 启动完成恒压判定余量：输出进入目标下方1V以内后，才允许累计CV启动完成计数。 */
#define DCDC_STARTUP_CV_CONFIRM_COUNT 5U                                                      /* 启动进入CV确认次数：电压环约500Hz，连续约10ms满足条件才退出STARTUP，避免单点采样误判。 */
#define DCDC_STARTUP_CC_CONFIRM_COUNT 3U                                                      /* 启动进入CC确认次数：电压环约500Hz，连续约6ms贴近输入限流才进入RUN_CC，过滤启动电流毛刺。 */
#define DCDC_TARGET_UNSET_EPSILON 0.1f                                                        /* 外部目标未初始化判断阈值：TargetVoltage/TargetCurrent接近0时保持当前运行目标。 */
#define DCDC_CC_ENTER_MARGIN_A 0.1f                                                           /* CC进入余量：输入电流或电压环电流参考距离限流值0.1A以内，才认为接近输入恒流边界。 */
#define DCDC_CC_EXIT_MARGIN_A 0.5f                                                            /* CC退出余量：输入电流和电压环电流参考都低于限流值0.5A以上，才允许退出恒流，形成滞回。 */
#define DCDC_CC_EXIT_VOLTAGE_MARGIN_V 1.0f                                                    /* CC退出电压余量：输出至少恢复到目标电压下方1V以内才允许回CV，避免重载限流时提前退出又立刻进CC。 */
#define DCDC_CC_OV_RELEASE_START_V 0.5f                                                       /* CC过压释放阈值：RUN_CC中输出高于目标0.5V后，不再强制满限流供能，先释放部分输入电流压住恒压偏高。 */
#define DCDC_CC_OV_RELEASE_MARGIN_A 0.8f                                                      /* CC过压释放电流余量：仅用于RUN_CC过压时降低目标输入电流，不参与CC退出滞回判断。 */
#define DCDC_CC_ENTER_CONFIRM_COUNT 3U                                                        /* CC进入确认次数：当前电压环约500Hz，连续约6ms满足条件才切入恒流，过滤单次采样尖峰。 */
#define DCDC_CC_EXIT_CONFIRM_COUNT 5U                                                         /* CC退出确认次数：当前电压环约500Hz，连续约10ms低于退出阈值才回恒压，避免CC/CV来回抖动。 */
#define I_MAX_LIMIT 14.0f                                                                     /* DCDC 软件输入限流上限：外部设置输入电流时不允许超过该值。 */

float gDcdcTargetVoltage = DCDC_DEFAULT_TARGET_VOLTAGE_V;                          /* DCDC运行目标电压：外部请求经过限幅和斜率限制后同步到该值，控制环统一使用该值。 */
float gDcdcInputCurrentLimit = 8.0f;                                               /* DCDC输入电流运行限值：后续由外部TargetCurrent限幅后同步，用于输入恒流和限流判断。 */
static volatile float gDcdcRequestedTargetVoltage = DCDC_DEFAULT_TARGET_VOLTAGE_V; /* DCDC外部请求目标电压：由DCDC_SetTargets()写入，ISR内再限幅和斜坡同步到运行目标。 */
static volatile float gDcdcRequestedInputCurrentLimit = 8.0f;                      /* DCDC外部请求输入限流：由DCDC_SetTargets()写入，避免外部直接改控制环运行限值。 */

/* 电压环PID：输出为输入电流目标，电流环再根据该目标调节PWM占空比。 */
static PID_Controller_t voltage_loop = {
    .Kp = 0.001f, /* 电压环比例系数：根据输出电压误差快速修正输入电流目标。 */
    .Ki = 0.005f, /* 电压环积分系数：用于消除恒压稳态误差，后续由动态限流钳位保护。 */
    .integral = 0.0f,
    .out = 0.0f,
    .integral_max = 18.0f, /* 电压环积分静态上限：实际运行还会被当前输入限流再次钳位。 */
    .integral_min = 0.0f}; /* 电压环输出是输入电流目标，不允许负积分拖慢轻载切重载恢复。 */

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

/* 停机斜坡参数：软停机时先把输入电流参考按斜率降到接近0，再关闭PWM。 */
#define STOP_SLOPE 5.0f       /* 停机输入电流下降斜率：SYS_STOPPING 下按5A/s降低 i_ref_ramped，避免直接断PWM造成输出突变。 */
#define STOP_CURRENT_MIN 1.0f /* 停机完成电流阈值：输入电流或电流参考降到该值附近后，允许进入 DCDC_Stop() 彻底关PWM。 */

/* 停机斜率换算：根据 ISR 频率和电流环分频换算为每次电流环执行的下降步进。 */
#define STOP_SLOPE_PER_CYCLE (STOP_SLOPE / ISR_FREQ)                 /* 10kHz ISR 单周期对应的停机电流下降量。 */
#define STOP_SLOPE_CURRENT (STOP_SLOPE_PER_CYCLE * CURRENT_LOOP_DIV) /* 电流环每次执行时使用的停机电流下降步进。 */

#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
/* ADC3采样相位扫描表：数组值写入TIM3_CH4比较寄存器，用于一次烧录内自动寻找较干净的采样位置。 */
static const uint32_t gDcdcAdc3PhaseScanTicks[DCDC_ADC3_PHASE_SCAN_COUNT] = {
    DCDC_ADC3_PHASE_TICK_0,
    DCDC_ADC3_PHASE_TICK_1,
    DCDC_ADC3_PHASE_TICK_2,
    DCDC_ADC3_PHASE_TICK_3,
    DCDC_ADC3_PHASE_TICK_4};
#endif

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
static uint8_t gDcdcCcEnterCount = 0U; /* CC进入确认计数：连续接近输入限流才累加，用于避免输入电流噪声导致误切恒流。 */
static uint8_t gDcdcCcExitCount = 0U;  /* CC退出确认计数：连续明显低于输入限流才累加，用于避免恒流和恒压状态反复跳变。 */
static uint8_t gDcdcStartupCvReadyCount = 0U; /* 启动进入CV确认计数：输出电压稳定接近目标且未贴限流时才累加，避免刚碰到目标就退出软启动。 */
static uint8_t gDcdcStartupCcReadyCount = 0U; /* 启动进入CC确认计数：带载启动时连续贴近最终输入限流才累加，用于明确进入输入恒流运行态。 */
static uint16_t gDcdcOverCurrentCount = 0U; /* DCDC输入硬过流连续计数：只在原始输入电流持续超过硬阈值时累加，避免单次采样尖峰误关断。 */
static uint16_t gDcdcOverVoltageCount = 0U; /* DCDC输出硬过压连续计数：输出电压持续超过内部硬阈值时才触发DCDC_ERR_OVER_V。 */
static uint16_t gDcdcInputUndervoltageCount = 0U; /* DCDC输入硬欠压连续计数：输入电压持续低于内部兜底阈值时才触发DCDC_ERR_INPUT_UNDER_V。 */
static float gDcdcStartupInputPowerLimitW = DCDC_STARTUP_INPUT_POWER_INITIAL_W; /* 启动阶段当前允许的输入功率上限：从24W起步，输入电压稳定时逐步放开到最大封顶值。 */

static void PID_ResetIntegral(PID_Controller_t *pid);
static void PID_ClampIntegral(PID_Controller_t *pid, float clamp_value);
static float PID_Compute(PID_Controller_t *pid, float error, bool enable_integral);
/* 对外部目标做上下限保护，避免上位机或寄存器误写超出本板安全范围。 */
static float DCDC_ClampTargetValue(float value, float minValue, float maxValue);
/* 对运行目标做斜率限制，避免目标电压或输入限流在运行中阶跃。 */
static float DCDC_SlewTargetValue(float currentValue, float targetValue, float step);
/* 计算启动阶段有效输入限流，避免启动时直接按外部10A限流猛拉输入功率。 */
static float DCDC_GetStartupInputCurrentLimit(float inputVoltage);
/* 启动阶段按输入电压和输出追踪状态放开输入功率上限，避免电堆被瞬时大功率拉垮，同时避免重载启动长期卡低压。 */
static void DCDC_UpdateStartupInputPowerLimit(float inputVoltage, float outputVoltage, float softTargetVoltage);
/* 从DCDC外部请求目标同步内部运行目标，启动前可立即同步，运行中按斜率同步。 */
static void DCDC_UpdateRunTargets(bool allowImmediate);
static SystemState_t dcdc_log_last_state = SYS_IDLE;
#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
static uint8_t gDcdcAdc3PhaseScanIndex = 0U;          /* ADC3相位扫描当前索引：对应gDcdcAdc3PhaseScanTicks数组，用于SWO标记当前测试点。 */
static uint32_t gDcdcAdc3PhaseScanStartTick = 0U;     /* ADC3相位扫描当前相位起始时间：用于判断5秒停留时间和0.5秒稳定时间。 */
static bool gDcdcAdc3PhaseScanStarted = false;        /* ADC3相位扫描启动标志：DCDC进入运行后置位，停机后复位，避免停机残留相位误判。 */
#endif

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
 * @brief 更新启动阶段当前允许的输入功率上限。
 * @param inputVoltage 当前DCDC输入电压，单位V。
 * @param outputVoltage 当前DCDC输出电压，单位V。
 * @param softTargetVoltage 当前启动软目标电压，单位V。
 * @retval 无。
 * @note 只在SYS_STARTUP阶段调用。Vin接近欠压边界时回退功率；Vin健康且输出明显追不上软目标时加快放开功率，兼顾电堆保护和重载直接启动。
 */
static void DCDC_UpdateStartupInputPowerLimit(float inputVoltage, float outputVoltage, float softTargetVoltage)
{
    float startupUnderVoltage = softTargetVoltage - outputVoltage;
    float powerStep = DCDC_STARTUP_INPUT_POWER_RAMP_STEP;

    if (system_state != SYS_STARTUP)
    {
        /* 非启动阶段不调整启动功率斜坡，运行态直接使用外部输入限流。 */
        return;
    }

    if (inputVoltage <= DCDC_STARTUP_VIN_REDUCE_V)
    {
        /* Vin已经接近外层欠压报警区，说明电堆或输入源跟不上，主动回退启动功率上限。 */
        if (gDcdcStartupInputPowerLimitW > DCDC_STARTUP_INPUT_POWER_INITIAL_W)
        {
            gDcdcStartupInputPowerLimitW -= DCDC_STARTUP_INPUT_POWER_REDUCE_STEP;
            if (gDcdcStartupInputPowerLimitW < DCDC_STARTUP_INPUT_POWER_INITIAL_W)
            {
                gDcdcStartupInputPowerLimitW = DCDC_STARTUP_INPUT_POWER_INITIAL_W;
            }
        }
    }
    else if (inputVoltage >= DCDC_STARTUP_VIN_RAMP_MIN_V)
    {
        if ((inputVoltage >= DCDC_STARTUP_VIN_FAST_RAMP_MIN_V) &&
            (startupUnderVoltage > DCDC_STARTUP_FAST_RAMP_UNDERVOLTAGE_V))
        {
            /* Vin仍健康且输出明显追不上软目标，说明当前启动功率太保守，允许更快放开。 */
            powerStep = DCDC_STARTUP_INPUT_POWER_FAST_RAMP_STEP;
        }

        /* Vin没有逼近欠压边界，允许按普通或快速步进放开启动输入功率。 */
        if (gDcdcStartupInputPowerLimitW < DCDC_STARTUP_INPUT_POWER_MAX_W)
        {
            gDcdcStartupInputPowerLimitW += powerStep;
            if (gDcdcStartupInputPowerLimitW > DCDC_STARTUP_INPUT_POWER_MAX_W)
            {
                gDcdcStartupInputPowerLimitW = DCDC_STARTUP_INPUT_POWER_MAX_W;
            }
        }
    }
    else
    {
        /* Vin低于普通放开门槛但还没到回退门槛，保持当前功率上限，等待电堆输入恢复。 */
    }
}

/**
 * @brief 计算启动阶段实际允许使用的输入限流。
 * @param inputVoltage 当前DCDC输入电压，单位V。
 * @retval 启动阶段有效输入限流，单位A。
 * @note 启动阶段按当前输入功率上限换算电流，再与外部TargetCurrent取较小值；该值只限制启动最多能拿多少输入功率，不代表启动必须按该功率供能。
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

    startupCurrentLimit = gDcdcStartupInputPowerLimitW / voltageForCalc;

    /* 启动限流不能超过外部设置值，避免用户设置小电流时被功率限制反向放大。 */
    if (startupCurrentLimit > gDcdcInputCurrentLimit)
    {
        startupCurrentLimit = gDcdcInputCurrentLimit;
    }

    /* 启动阶段使用独立低电流下限，避免高Vin时1A运行下限把24W保险功率抬高。 */
    if (startupCurrentLimit < DCDC_STARTUP_INPUT_CURRENT_MIN_A)
    {
        startupCurrentLimit = DCDC_STARTUP_INPUT_CURRENT_MIN_A;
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
 * @brief 清零DCDC内部硬保护连续计数。
 * @param 无。
 * @retval 无。
 * @note 本函数只清保护去抖计数，不改变保护阈值、PWM状态或控制环输出；用于启动、停机、待机和强关断边界收尾。
 */
static void DCDC_ResetProtectionCounters(void)
{
    /* 每次重新进入可控状态前都清零连续计数，避免上一次过压/过流/欠压边缘样本污染下一轮启动。 */
    gDcdcOverCurrentCount = 0U;
    gDcdcOverVoltageCount = 0U;
    gDcdcInputUndervoltageCount = 0U;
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
static float gDcdcInputCurrentCtrlFiltered = 0.0f; /* DCDC控制用输入电流滤波值：用于电流环、CC/CV和DCM判断，不参与硬保护。 */
static bool gDcdcInputCurrentCtrlFilterReady = false; /* 控制用输入电流滤波器是否已初始化，避免启动首拍从0A慢慢爬升。 */
static volatile uint16_t gDcdcLebHitCountDbg = 0U;       /* LEB命中次数：统计500ms窗口内电流尖峰被屏蔽的次数。 */
static volatile float gDcdcInputCurrentRawDbg = 0.0f;    /* 原始输入电流调试值：直接来自ADC换算值，用于和控制用电流对比。 */
static volatile float gDcdcInputCurrentCtrlDbg = 0.0f;   /* 控制用输入电流调试值：经过LEB屏蔽后的电流，用于判断电流环实际看到什么。 */
static volatile float gDcdcLebPeakDeltaDbg = 0.0f;       /* LEB窗口内最大尖峰差值：用于判断尖峰阈值是否合适。 */
static volatile float gDcdcInputCurrentRawMinDbg = 0.0f; /* 500ms窗口内原始输入电流最小值：用于判断固定负载下ADC读数下沿。 */
static volatile float gDcdcInputCurrentRawMaxDbg = 0.0f; /* 500ms窗口内原始输入电流最大值：用于判断固定负载下ADC读数上沿。 */
static volatile float gDcdcInputCurrentCtrlMinDbg = 0.0f; /* 500ms窗口内控制用输入电流最小值：用于判断LEB后电流是否更稳定。 */
static volatile float gDcdcInputCurrentCtrlMaxDbg = 0.0f; /* 500ms窗口内控制用输入电流最大值：用于判断LEB后电流是否仍明显抖动。 */
static volatile float gDcdcInputCurrentRawStepMaxDbg = 0.0f; /* 500ms窗口内原始输入电流最大单周期跳变：用于判断是否存在相邻采样突跳。 */
static float gDcdcInputCurrentRawPrevDbg = 0.0f;         /* 上一周期原始输入电流：仅用于计算单周期跳变量。 */
static bool gDcdcInputCurrentStatsReadyDbg = false;      /* 输入电流窗口统计是否已初始化，避免第一拍把0A当作最小值。 */
static volatile float gDcdcInputVoltageMinDbg = 0.0f;    /* 500ms窗口内DCDC输入电压最小值：用于抓取台式电源显示看不到的瞬时输入跌落。 */
static volatile float gDcdcInputUndervoltageTripVinDbg = 0.0f; /* 最近一次DCDC输入欠压触发瞬间的输入电压：用于确认是否真的低于内部12V阈值。 */
static volatile uint16_t gDcdcInputUndervoltageCountDbg = 0U;  /* 最近一次DCDC输入欠压连续计数：用于判断欠压是否持续到保护去抖次数。 */
static bool gDcdcInputVoltageStatsReadyDbg = false;      /* 输入电压窗口统计是否已初始化，避免待机0V或旧值污染运行窗口。 */
static float gDcmVoltageTrimDbg = 0.0f;  /* DCM输出过压扣减duty调试值，500ms SWO快照读取，禁止在10kHz中断内直接打印。 */
static float gDcmOverVoltageDbg = 0.0f;  /* DCM输出高于目标的电压差调试值，单位V，用于判断过压修正是否触发。 */
static float gDcmCorrectionDbg = 0.0f;   /* DCM电流参考补偿duty调试值，用于和过压扣减量一起判断最终duty来源。 */
static float gDcmSlowVoltageTrim = 0.0f; /* DCM慢速降duty修正量：只在轻载持续过压时累加，用于避免一次性大幅扣duty导致过流。 */
static bool gDcdcPfmActive = false;      /* PFM跳脉冲状态：极轻载且连续PWM最小能量仍过大时置位，用于临时降低平均输入能量。 */
static bool gDcdcPfmHardActive = false;  /* 硬PFM状态：过压更高时连续关闭PWM，避免普通PFM打一拍仍继续给输出电容补能量。 */
static uint8_t gDcdcPfmSkipTicks = 0U;   /* PFM跳脉冲计数：记录当前已经连续跳过多少个PWM周期，达到上限后允许打一拍PWM。 */
static float gDcdcPfmOverVoltageDbg = 0.0f; /* PFM触发判断用的输出过压量，单位V，供低频SWO日志确认PFM是否按预期介入。 */
static float v_ref_soft = 0.0f;          // 软启动实时目标电压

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
    float lebCurrentDelta = 0.0f; /* 当前原始电流相对上一可信电流的增量，用于判断是否可能采到开关尖峰。 */
    float rawCurrentStep = 0.0f; /* 当前原始输入电流相对上一周期的跳变量，用于统计固定负载下采样抖动。 */
    float adc3InputCurrentAvg = 0.0f; /* ADC3 PWM定相8点平均输入电流，只作为控制环候选输入。 */
    float effectiveInputCurrentLimit = 0.0f; /* 当前控制周期实际使用的输入限流：启动阶段取电堆友好功率限流，运行阶段取外部目标限流。 */
    bool adc3InputCurrentAvgValid = false; /* ADC3平均值有效标志；无效时自动回退ADC2原始电流控制。 */

    /* ========== 1. 高速采样 (必须最先执行) ========== */
    ADC_Process_DCDC_FastData();
    ADC_Process_DCDC_PwmSyncData(); /* 读取 ADC3 最近8个PWM定相输入电流并更新平均值；硬保护仍使用ADC2原始电流。 */

    /* 运行中同步外部目标：上位机大跨度改目标时，内部目标按斜率跟随，避免控制目标突跳。 */
    DCDC_UpdateRunTargets(false);

    v_input = DCDC_Voltage_IN; // 输入电压 (电堆电压)
    i_input = DCDC_Current_IN; // 输入电流
    v_bus = DCDC_Voltage_OUT;  // 母线输出电压
    i_input_ctrl = i_input;
    adc3InputCurrentAvgValid = ADC_Get_DCDC_PwmSyncAverage(&adc3InputCurrentAvg, NULL, NULL);
    if (adc3InputCurrentAvgValid == true)
    {
        /* ADC3平均值来自最近8个PWM周期，用于降低单点采到MOS开关噪声后对电流环和CC/CV判断的冲击。 */
        i_input_ctrl = adc3InputCurrentAvg;
    }
    lebCurrentDelta = i_input_ctrl - leb_last_i_input;
    DCDC_UpdateStartupInputPowerLimit(v_input, v_bus, v_ref_soft); /* 启动阶段根据Vin安全余量和输出追踪情况，智能放开或回退输入功率上限。 */
    effectiveInputCurrentLimit = (system_state == SYS_STARTUP)
                                     ? DCDC_GetStartupInputCurrentLimit(v_input)
                                     : gDcdcInputCurrentLimit; /* 启动阶段使用按输入功率换算的安全限流，运行后恢复外部设置的输入限流。 */

    /* LEB只处理控制用电流：MOS开关尖峰通常表现为输入电流突高，硬过流保护仍使用原始i_input */
    if (system_state == SYS_IDLE)
    {
        skip_cnt = 0U;
        leb_last_i_input = i_input_ctrl;
        leb_i_input_ready = false;
        gDcdcInputCurrentCtrlFiltered = 0.0f; /* 待机时清空控制用滤波值，下一次启动用首个有效样本重新初始化。 */
        gDcdcInputCurrentCtrlFilterReady = false; /* 待机时标记滤波器未就绪，避免停机残留影响下次启动。 */
        gDcdcLebHitCountDbg = 0U;       /* 待机时清零LEB命中计数，避免下次启动日志继承旧窗口。 */
        gDcdcLebPeakDeltaDbg = 0.0f;    /* 待机时清零尖峰差值，保证下一次运行重新统计采样噪声。 */
        gDcdcInputCurrentStatsReadyDbg = false; /* 待机时关闭窗口统计，下一次运行重新用首个有效样本初始化。 */
        gDcdcInputCurrentRawStepMaxDbg = 0.0f;  /* 待机时清零单周期最大跳变，避免停机噪声进入运行统计。 */
        gDcdcInputVoltageStatsReadyDbg = false; /* 待机时关闭输入电压窗口统计，下一次运行重新记录本次最低输入电压。 */
        gDcdcCcEnterCount = 0U;         /* 待机时不保留CC进入确认计数，避免外部状态复位后继承运行期边界判断。 */
        gDcdcCcExitCount = 0U;          /* 待机时不保留CC退出确认计数，保证下次启动后重新确认CC/CV切换。 */
        gDcdcStartupCvReadyCount = 0U;  /* 待机时清零启动CV完成计数，保证下次软启动从0开始确认。 */
        gDcdcStartupCcReadyCount = 0U;  /* 待机时清零启动CC完成计数，避免旧启动过程残留影响下一次启动。 */
        DCDC_ResetProtectionCounters(); /* 待机时清零内部保护连续计数，避免停机后仍保留过压/过流边缘计数。 */
        gDcdcPfmActive = false;        /* 待机时禁止保留PFM跳脉冲状态，避免下次启动继承轻载过压抑制动作。 */
        gDcdcPfmHardActive = false;    /* 待机时退出硬PFM，保证重新启动不会继承连续关PWM状态。 */
        gDcdcPfmSkipTicks = 0U;        /* 待机时清零PFM计数，保证重新启动后从连续PWM软启动流程开始。 */
        gDcdcPfmOverVoltageDbg = 0.0f; /* 待机时清零PFM调试量，避免SWO日志误读上一次运行残留。 */
        i_ref_target = 0.0f;           /* 待机时不允许电压环继续保留目标电流，避免停机后旧电流请求污染下一次启动。 */
        i_ref_ramped = 0.0f;           /* 待机时清零斜坡电流，保证下次启动从软启动限流重新爬升。 */
        duty_cycle = 0.0f;             /* 待机时清零本次计算占空比，防止后续日志误读为仍有控制输出。 */
        gDutyPrevious = DUTY_MIN;      /* 待机时复位duty限速起点，下一次启动从最小占空比开始。 */
        PID_ResetIntegral(&voltage_loop); /* 待机状态不运行电压环，积分必须清零，避免目标48V与实际输入电压差把积分顶到限流。 */
        PID_ResetIntegral(&current_loop); /* 待机状态不运行电流环，积分清零后下一次启动由实时采样重新建立反馈。 */
        PWM_Disable();                 /* 待机状态必须保持PWM关闭，避免控制中断继续向功率级输出脉冲。 */
        return;                        /* IDLE不是控制状态，直接退出ISR，禁止继续执行电压环、CC/CV判断和PWM更新。 */
    }
    else if (leb_i_input_ready == false)
    {
        leb_last_i_input = i_input_ctrl;
        leb_i_input_ready = true;
    }
    else if ((lebCurrentDelta > DCDC_LEB_CURRENT_SPIKE_DELTA_A) &&
             (skip_cnt < DCDC_LEB_HOLD_MAX_TICKS))
    {
        skip_cnt++;
        i_input_ctrl = leb_last_i_input;
        gDcdcLebHitCountDbg++;

        if (lebCurrentDelta > gDcdcLebPeakDeltaDbg)
        {
            /* 记录500ms窗口内最大尖峰，用于后续判断3A阈值是否太大或太小。 */
            gDcdcLebPeakDeltaDbg = lebCurrentDelta;
        }
    }
    else
    {
        skip_cnt = 0U;
        leb_last_i_input = i_input_ctrl;
    }

    if (gDcdcInputVoltageStatsReadyDbg == false)
    {
        /* 运行后的第一拍用当前输入电压初始化窗口，避免待机或上一次测试的旧值进入本次欠压诊断。 */
        gDcdcInputVoltageMinDbg = v_input;
        gDcdcInputVoltageStatsReadyDbg = true;
    }
    else if (v_input < gDcdcInputVoltageMinDbg)
    {
        /* 只记录窗口最低值，不影响控制；用于确认DCDC内部是否曾在10kHz中断里看到输入电压跌破12V。 */
        gDcdcInputVoltageMinDbg = v_input;
    }

    if (system_state != SYS_IDLE)
    {
        if (gDcdcInputCurrentCtrlFilterReady == false)
        {
            /* 首个有效样本直接初始化滤波器，避免从0A开始滤波造成启动阶段限流判断滞后。 */
            gDcdcInputCurrentCtrlFiltered = i_input_ctrl;
            gDcdcInputCurrentCtrlFilterReady = true;
        }
        else
        {
            /* 只滤控制用电流，压住ADC相位抖动；原始i_input继续用于硬过流保护，避免保护动作变慢。 */
            gDcdcInputCurrentCtrlFiltered +=
                DCDC_INPUT_CURRENT_CTRL_FILTER_ALPHA * (i_input_ctrl - gDcdcInputCurrentCtrlFiltered);
        }
        i_input_ctrl = gDcdcInputCurrentCtrlFiltered;
    }

    gDcdcInputCurrentRawDbg = i_input;       /* 低频日志读取该值，用于确认ADC原始电流是否抖动。 */
    gDcdcInputCurrentCtrlDbg = i_input_ctrl; /* 低频日志读取该值，用于确认LEB后电流是否被稳定住。 */

    if (system_state != SYS_IDLE)
    {
        if (gDcdcInputCurrentStatsReadyDbg == false)
        {
            /* 进入运行后的第一拍用当前样本初始化窗口，避免0A初值污染min/max。 */
            gDcdcInputCurrentRawMinDbg = i_input;
            gDcdcInputCurrentRawMaxDbg = i_input;
            gDcdcInputCurrentCtrlMinDbg = i_input_ctrl;
            gDcdcInputCurrentCtrlMaxDbg = i_input_ctrl;
            gDcdcInputCurrentRawStepMaxDbg = 0.0f;
            gDcdcInputCurrentRawPrevDbg = i_input;
            gDcdcInputCurrentStatsReadyDbg = true;
        }
        else
        {
            rawCurrentStep = fabsf(i_input - gDcdcInputCurrentRawPrevDbg);
            gDcdcInputCurrentRawPrevDbg = i_input;

            if (i_input < gDcdcInputCurrentRawMinDbg)
            {
                gDcdcInputCurrentRawMinDbg = i_input;
            }
            if (i_input > gDcdcInputCurrentRawMaxDbg)
            {
                gDcdcInputCurrentRawMaxDbg = i_input;
            }
            if (i_input_ctrl < gDcdcInputCurrentCtrlMinDbg)
            {
                gDcdcInputCurrentCtrlMinDbg = i_input_ctrl;
            }
            if (i_input_ctrl > gDcdcInputCurrentCtrlMaxDbg)
            {
                gDcdcInputCurrentCtrlMaxDbg = i_input_ctrl;
            }
            if (rawCurrentStep > gDcdcInputCurrentRawStepMaxDbg)
            {
                /* 单周期跳变越大，越像ADC采样相位或尖峰问题；后续用它判断是否需要降低LEB阈值。 */
                gDcdcInputCurrentRawStepMaxDbg = rawCurrentStep;
            }
        }
    }

    if (system_state != SYS_IDLE)
    {
        if (i_input >= I_CRITICAL_LIMIT)
        {

            if (++gDcdcOverCurrentCount > DCDC_OVER_CURRENT_TRIP_COUNT)
            { /* 输入电流连续超过硬阈值才关断，避免单次ADC尖峰误触发过流保护。 */
                DCDC_ForceShutdown(DCDC_ERR_OVER_I);
            }
            return;
        }
        else
        {
            gDcdcOverCurrentCount = 0U;
        }

        if (v_bus >= V_BUS_MAX_LINIT)
        {
            if (++gDcdcOverVoltageCount > DCDC_OVER_VOLTAGE_TRIP_COUNT)
            { /* 输出电压连续超过内部过压阈值才关断，避免瞬时毛刺误报DCDC过压。 */
                DCDC_ForceShutdown(DCDC_ERR_OVER_V);
            }

            return;
        }
        else
        {
            gDcdcOverVoltageCount = 0U;
        }

        /* 欠压保护 */
        if (v_input <= V_IN_MIN_LIMIT)
        {
            if (++gDcdcInputUndervoltageCount > DCDC_INPUT_UNDERVOLTAGE_TRIP_COUNT)
            { /* 输入电压连续低于内部兜底阈值才关断，避免启动瞬间单点采样误判。 */
                gDcdcInputUndervoltageCountDbg = gDcdcInputUndervoltageCount; /* 强关断会清保护计数，先锁存触发前计数供低频日志确认。 */
                gDcdcInputUndervoltageTripVinDbg = v_input; /* 保护触发前锁存瞬时输入电压，后续低频SWO用于核对真实触发点。 */
                DCDC_ForceShutdown(DCDC_ERR_INPUT_UNDER_V);
            }
            else
            {
                gDcdcInputUndervoltageCountDbg = gDcdcInputUndervoltageCount; /* 欠压期间持续更新计数，便于判断是否达到保护去抖阈值。 */
            }
            return; // 直接退出，不再执行控制
        }
        else
        {
            gDcdcInputUndervoltageCount = 0U;
            gDcdcInputUndervoltageCountDbg = 0U; /* 输入电压恢复后清零诊断计数，避免低频日志误以为仍在连续欠压。 */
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

        /* 电压环积分分离策略：
         * 1. 限流模式下停止积分
         * 2. 误差超过阈值时停止积分
         */
        bool enable_integral = true;

        if (system_state == SYS_RUN_CC)
        {
            /* 限流模式：立即停止电压环积分 */
            //  enable_integral = false;
        }
        else if (fabsf(voltage_error) >= V_ERR_THRESHOLD)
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
                float startupCvThreshold = gDcdcTargetVoltage - DCDC_STARTUP_CV_READY_MARGIN_V; /* CV启动完成电压阈值：接近运行目标后才允许退出软启动。 */
                float startupCcThreshold = gDcdcInputCurrentLimit - DCDC_CC_ENTER_MARGIN_A;      /* 启动进入CC阈值：用最终输入限流判断，避免启动功率限流未释放时提前进入RUN_CC。 */
                float startupVoltageError = 0.0f;                                                /* 启动阶段电压误差：使用软启动目标计算，避免直接按最终目标猛拉电流。 */
                bool startupTargetReady = false;                                                 /* 软启动目标是否已经爬到运行目标，用于防止目标还在爬坡时提前退出STARTUP。 */
                bool startupCvReady = false;                                                     /* 本拍是否满足进入CV运行态条件。 */
                bool startupCcReady = false;                                                     /* 本拍是否满足进入CC运行态条件。 */

                /* 阈值做非负保护，避免后续比较在异常目标下出现反向判断。 */
                if (startupCvThreshold < 0.0f)
                {
                    startupCvThreshold = 0.0f;
                }

                /* 输入限流阈值也要做非负保护，避免低限流设置时一启动就误判贴近限流。 */
                if (startupCcThreshold < 0.0f)
                {
                    startupCcThreshold = 0.0f;
                }

                /* 让参考电压从当前实际输入电压缓慢爬升到目标电压，降低启动瞬间输出过冲和输入电流冲击。 */
                if (v_ref_soft < gDcdcTargetVoltage)
                {
                    v_ref_soft += 0.05f; // 每 10ms 增加 0.5V
                    if (v_ref_soft > gDcdcTargetVoltage)
                    {
                        v_ref_soft = gDcdcTargetVoltage;
                    }
                }

                startupTargetReady = (v_ref_soft >= gDcdcTargetVoltage);

                /* 使用爬升后的软目标计算电压环输出，启动阶段不直接按最终目标猛拉输入电流。 */
                startupVoltageError = v_ref_soft - v_bus;
                i_ref_target = PID_Compute(&voltage_loop, startupVoltageError, true);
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

                /* 进入CV：软目标已到最终目标、输出电压连续接近目标、且输入电流没有贴近限流。 */
                startupCvReady = ((startupTargetReady == true) &&
                                  (v_bus >= startupCvThreshold) &&
                                  (i_input_ctrl < startupCcThreshold));

                /* 进入CC：只有最终输入限流没有被启动功率限流压低时，才允许从STARTUP切入RUN_CC，避免提前释放10A等高限流。 */
                startupCcReady = ((i_ref_target >= startupCcThreshold) &&
                                  (i_input_ctrl >= startupCcThreshold) &&
                                  (gDcdcInputCurrentLimit <= (effectiveInputCurrentLimit + DCDC_CC_ENTER_MARGIN_A)));

                if (startupCvReady == true)
                {
                    /* CV启动完成要求连续确认，避免单个ADC电压样本刚好接近目标就退出软启动。 */
                    if (gDcdcStartupCvReadyCount < DCDC_STARTUP_CV_CONFIRM_COUNT)
                    {
                        gDcdcStartupCvReadyCount++;
                    }
                }
                else
                {
                    /* 电压未稳定接近目标或仍贴限流时，重新累计CV完成计数。 */
                    gDcdcStartupCvReadyCount = 0U;
                }

                if (startupCcReady == true)
                {
                    /* 带载启动进入CC也要求连续确认，避免输入电流毛刺导致误入恒流。 */
                    if (gDcdcStartupCcReadyCount < DCDC_STARTUP_CC_CONFIRM_COUNT)
                    {
                        gDcdcStartupCcReadyCount++;
                    }
                }
                else
                {
                    /* 未连续贴近最终输入限流时，不允许启动阶段提前切到RUN_CC。 */
                    gDcdcStartupCcReadyCount = 0U;
                }

                if (gDcdcStartupCcReadyCount >= DCDC_STARTUP_CC_CONFIRM_COUNT)
                {
                    /* 重载且确实达到最终输入限流时进入CC，后续由已有CC/CV迟滞逻辑接管。 */
                    system_state = SYS_RUN_CC;
                    DCDC_LogStateChange(system_state, 14U);
                    gDcdcStartupCvReadyCount = 0U;
                    gDcdcStartupCcReadyCount = 0U;
                    gDcdcCcEnterCount = 0U;
                    gDcdcCcExitCount = 0U;
                    i_ref_target = gDcdcInputCurrentLimit;
                    PID_ClampIntegral(&voltage_loop, gDcdcInputCurrentLimit);
                }
                else if (gDcdcStartupCvReadyCount >= DCDC_STARTUP_CV_CONFIRM_COUNT)
                {
                    /* 输出连续接近目标且未贴限流时进入CV，避免旧逻辑在目标90%处过早退出STARTUP。 */
                    system_state = SYS_RUN_CV;
                    DCDC_LogStateChange(system_state, 13U);
                    gDcdcStartupCvReadyCount = 0U;
                    gDcdcStartupCcReadyCount = 0U;
                    gDcdcCcEnterCount = 0U;
                    gDcdcCcExitCount = 0U;
                }
                else
                {
                    /* 启动条件还不稳定，继续留在STARTUP按软目标和启动限流爬升。 */
                }
            }

            else
            {
                gDcdcStartupCvReadyCount = 0U; /* 非启动态不保留启动完成计数，后续重新启动必须重新确认。 */
                gDcdcStartupCcReadyCount = 0U; /* 非启动态不保留启动进CC计数，避免运行态切换污染下一次启动。 */
                float ccEnterThreshold = effectiveInputCurrentLimit - DCDC_CC_ENTER_MARGIN_A; /* CC进入阈值：略低于限流值，避免浮点误差导致贴边不进入。 */
                float ccExitThreshold = effectiveInputCurrentLimit - DCDC_CC_EXIT_MARGIN_A;   /* CC退出阈值：明显低于限流值，和进入阈值形成滞回。 */
                float ccOvReleaseTarget = effectiveInputCurrentLimit - DCDC_CC_OV_RELEASE_MARGIN_A; /* CC过压释放目标：只在RUN_CC输出偏高时使用，避免继续按满限流供能。 */
                bool ccEnterCondition = false;                                                /* CC进入条件：本拍是否接近输入限流边界。 */
                bool ccExitCondition = false;                                                 /* CC退出条件：本拍是否已经离开输入限流边界。 */
                bool ccExitVoltageReady = false;                                              /* CC退出电压条件：输出接近目标后才允许回CV，避免电压仍偏低时状态反复跳变。 */
                bool ccExitVoltageUpperReady = false;                                         /* CC退出电压上沿条件：输出仍明显高于目标时先留在CC内释放电流，避免直接交给CV造成电流目标突降。 */
                bool ccOverVoltageRelease = false;                                            /* CC过压释放标志：RUN_CC中输出偏高时，把强制限流目标从满限流降到过压释放目标。 */

                /* 限流阈值做下限保护，避免外部限流较低时减余量后出现负阈值。 */
                if (ccEnterThreshold < 0.0f)
                {
                    ccEnterThreshold = 0.0f;
                }

                /* 退出阈值也必须保持非负，否则小限流工况下会永远无法退出CC。 */
                if (ccExitThreshold < 0.0f)
                {
                    ccExitThreshold = 0.0f;
                }

                /* 过压释放目标也做非负保护，避免极小输入限流设置下算出负目标电流。 */
                if (ccOvReleaseTarget < 0.0f)
                {
                    ccOvReleaseTarget = 0.0f;
                }

                /* 进入CC以实际输入电流为准：电压环参考值会因电压误差短暂顶到限流，不能单独作为恒流状态依据。 */
                ccEnterCondition = (i_input_ctrl >= ccEnterThreshold);

                /* 退出CC的电压条件：输出还没接近目标时继续留在CC，说明当前负载仍需要限流供能。 */
                ccExitVoltageReady = (v_bus >= (gDcdcTargetVoltage - DCDC_CC_EXIT_VOLTAGE_MARGIN_V));
                ccExitVoltageUpperReady = (v_bus <= (gDcdcTargetVoltage + DCDC_CC_OV_RELEASE_START_V));
                ccOverVoltageRelease = (ccExitVoltageUpperReady == false);

                /* 退出CC：电压已接近目标，并且没有明显高于目标；避免带着负积分直接进CV后把输入电流打得过低。 */
                ccExitCondition = ((i_ref_target <= ccExitThreshold) &&
                                   (i_input_ctrl <= ccExitThreshold) &&
                                   (ccExitVoltageReady == true) &&
                                   (ccExitVoltageUpperReady == true));

                if (system_state == SYS_RUN_CC)
                {
                    gDcdcCcEnterCount = 0U; /* 已经处于CC时不再累计进入计数，避免退出后立刻被旧计数拉回CC。 */

                    if (ccExitCondition == true)
                    {
                        /* 退出CC需要连续确认，避免输入电流采样抖动导致CC/CV来回跳。 */
                        if (gDcdcCcExitCount < DCDC_CC_EXIT_CONFIRM_COUNT)
                        {
                            gDcdcCcExitCount++;
                        }
                    }
                    else
                    {
                        /* 仍贴着限流运行，清零退出计数，保持恒流状态。 */
                        gDcdcCcExitCount = 0U;
                    }

                    if (gDcdcCcExitCount >= DCDC_CC_EXIT_CONFIRM_COUNT)
                    {
                        float ccCvHandoffIntegral = i_ref_ramped - (voltage_loop.Kp * voltage_error); /* CC转CV积分预置值：让下一拍电压环输出接近当前斜坡电流，避免交接瞬间掉压。 */

                        /* 预置积分不能为负，也不能超过当前有效输入限流，避免CV接手时突然请求反向或过大的输入电流。 */
                        if (ccCvHandoffIntegral < 0.0f)
                        {
                            ccCvHandoffIntegral = 0.0f;
                        }
                        else if (ccCvHandoffIntegral > effectiveInputCurrentLimit)
                        {
                            ccCvHandoffIntegral = effectiveInputCurrentLimit;
                        }
                        else
                        {
                            /* 预置积分已经在安全范围内，不需要额外处理。 */
                        }

                        /* 连续低于退出阈值后才回CV，并先让电压环接住当前电流，降低RUN_CC到RUN_CV切换时的目标电流突变。 */
                        voltage_loop.integral = ccCvHandoffIntegral;
                        voltage_loop.out = i_ref_ramped;
                        i_ref_target = i_ref_ramped;
                        system_state = SYS_RUN_CV;
                        DCDC_LogStateChange(system_state, 13U);
                        gDcdcCcExitCount = 0U;
                    }
                    else
                    {
                        if (ccOverVoltageRelease == true)
                        {
                            /* CC状态下输出已经高于目标，不能继续强制满限流供能；单独使用过压释放目标，避免改变CC退出滞回。 */
                            i_ref_target = ccOvReleaseTarget;
                            PID_ClampIntegral(&voltage_loop, ccOvReleaseTarget);
                        }
                        else
                        {
                            /* 留在CC且未过压时继续按输入限流供能，保证重载启动或重载运行不会因为电压环瞬态而掉压。 */
                            i_ref_target = effectiveInputCurrentLimit;
                            PID_ClampIntegral(&voltage_loop, effectiveInputCurrentLimit); // gaipwm
                        }
                    }
                }
                else
                {
                    gDcdcCcExitCount = 0U; /* 非CC状态不累计退出计数，保证下一次进入CC后重新确认退出。 */

                    if (ccEnterCondition == true)
                    {
                        /* 进入CC也要求连续确认，过滤LEB之后仍可能存在的输入电流采样尖峰。 */
                        if (gDcdcCcEnterCount < DCDC_CC_ENTER_CONFIRM_COUNT)
                        {
                            gDcdcCcEnterCount++;
                        }
                    }
                    else
                    {
                        /* 未接近限流时清零进入计数，下一次必须重新连续满足。 */
                        gDcdcCcEnterCount = 0U;
                    }

                    if (gDcdcCcEnterCount >= DCDC_CC_ENTER_CONFIRM_COUNT)
                    {
                        /* 连续接近限流后才切入CC，降低输入电流抖动造成的状态机误判。 */
                        system_state = SYS_RUN_CC;
                        DCDC_LogStateChange(system_state, 14U);
                        gDcdcCcEnterCount = 0U;
                        i_ref_target = effectiveInputCurrentLimit;
                        PID_ClampIntegral(&voltage_loop, effectiveInputCurrentLimit); // gaipwm
                    }
                    else
                    {
                        /* 保持在恒压模式：未连续确认限流前，状态仍按CV处理。 */
                        system_state = SYS_RUN_CV;
                        DCDC_LogStateChange(system_state, 13U);

                        /* 限流退出时，如果误差小，允许重新积分。 */
                        if (fabsf(voltage_error) < V_ERR_THRESHOLD)
                        {
                            // 积分器已自动启用
                        }
                    }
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
        // DCM进入/退出阈值使用宏定义，保留1A滞回空间防止模式切跳。
        float dcmUnderVoltage = current_v_target - v_bus; /* DCM模式判定用欠压量：正值越大，说明当前输出越需要继续加能量。 */

        if ((i_ref_ramped > DCDC_DCM_FORCE_CCM_I_REF_A) &&
            (dcmUnderVoltage > DCDC_DCM_FORCE_CCM_UNDERVOLTAGE_V))
        {
            /* 23Ω重载启动时可能被DCM近似开环卡在38~40V；此时电流参考已经很高，应退出DCM交给CCM电流环拉升。 */
            g_sys_data.is_dcm = false;
        }
        else if (i_input_ctrl < DCDC_DCM_ENTER_CURRENT_A &&
                 duty_cycle < (duty_ff + DCDC_DCM_DUTY_FF_MARGIN))
        {
            g_sys_data.is_dcm = true;
        }
        else if (i_input_ctrl > DCDC_DCM_EXIT_CURRENT_A)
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
                // 使用 STOP_CURRENT_MIN 做归一化基准，保证斜坡接近停机阈值时占空比也接近 0。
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
        else if (system_state == SYS_STOPPING && i_ref_ramped <= STOP_CURRENT_MIN)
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
            bool hardPfmAllowed = ((system_state == SYS_RUN_CV) ||
                                   (system_state == SYS_STARTUP)); /* 硬PFM允许恒压运行和启动阶段介入：启动时如果输出跑在软目标前面，先关PWM等软目标追上，避免500Ω这类超轻载启动过压。 */
            gDcdcPfmOverVoltageDbg = pfmOverVoltage; /* 记录PFM判断电压，方便现场确认PFM是否只在极轻载过压时介入。 */

            if ((hardPfmAllowed == true) && (pfmOverVoltage >= DCDC_PFM_HARD_OV_ENTER_V))
            {
                gDcdcPfmHardActive = true; /* 输出已经明显高于目标时，大卸载多余能量会先顶高母线，直接连续关PWM兜底。 */
                gDcdcPfmActive = true;     /* 硬PFM属于PFM兜底的一种，保持active置位，方便日志和普通PFM状态衔接。 */
                gDcdcPfmSkipTicks = 0U;    /* 进入硬PFM时清零普通跳脉冲计数，退出后重新从关断周期开始。 */
            }
            else if ((hardPfmAllowed == false) || (pfmOverVoltage <= DCDC_PFM_HARD_OV_EXIT_V))
            {
                gDcdcPfmHardActive = false; /* 电压回到硬PFM退出区间后，不再连续关PWM，交给普通PFM或正常PWM继续控制。 */
            }
            else
            {
                /* 硬PFM滞回区间保持原状态，避免输出在目标+2V附近反复进出连续关断。 */
            }

            if (gDcdcPfmHardActive == true)
            {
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
                    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0U);
                }
                else
                {
                    gDcdcPfmSkipTicks = 0U; /* 跳过指定周期后打一拍PWM，避免极轻载下输出完全断能导致明显掉压。 */
                    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, DCDC_PWM_COMPARE_TICKS_FROM_DUTY(duty_cycle));
                }
            }
            else
            {
                // 设置PWM占空比
                __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, DCDC_PWM_COMPARE_TICKS_FROM_DUTY(duty_cycle));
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
    DCDC_ResetProtectionCounters(); /* 上电初始化时清零内部保护计数，保证首次启动没有历史边界状态。 */

    i_ref_target = 0.0f;
    i_ref_ramped = 0.0f;
    v_in_previous = 0.0f;
    skip_cnt = 0U;
    leb_last_i_input = 0.0f;
    leb_i_input_ready = false;
    gDcdcLebHitCountDbg = 0U;       /* 初始化时清零LEB命中次数，保证第一次日志窗口只统计本次运行。 */
    gDcdcInputCurrentRawDbg = 0.0f; /* 初始化时清零原始电流调试值，避免SWO显示上一次运行残留。 */
    gDcdcInputCurrentCtrlDbg = 0.0f; /* 初始化时清零控制用电流调试值，保证日志从确定状态开始。 */
    gDcdcLebPeakDeltaDbg = 0.0f;    /* 初始化时清零最大尖峰差值，后续重新评估LEB阈值。 */
    gDcdcInputCurrentRawMinDbg = 0.0f; /* 初始化时清零原始电流窗口最小值，避免旧窗口污染新测试。 */
    gDcdcInputCurrentRawMaxDbg = 0.0f; /* 初始化时清零原始电流窗口最大值，下一次运行重新统计。 */
    gDcdcInputCurrentCtrlMinDbg = 0.0f; /* 初始化时清零控制用电流窗口最小值，保证日志从确定状态开始。 */
    gDcdcInputCurrentCtrlMaxDbg = 0.0f; /* 初始化时清零控制用电流窗口最大值，保证日志从确定状态开始。 */
    gDcdcInputCurrentRawStepMaxDbg = 0.0f; /* 初始化时清零原始电流最大单周期跳变。 */
    gDcdcInputCurrentRawPrevDbg = 0.0f;    /* 初始化时清零上一周期原始电流，用运行首拍重新赋值。 */
    gDcdcInputCurrentStatsReadyDbg = false; /* 初始化时标记窗口统计未就绪，避免0A被当作有效样本。 */
    gDcdcInputVoltageMinDbg = 0.0f;         /* 初始化时清零输入电压窗口最小值，首次运行后再用有效采样建立窗口。 */
    gDcdcInputUndervoltageTripVinDbg = 0.0f; /* 初始化时清零欠压触发电压锁存值，避免上一次烧录或复位前数据残留。 */
    gDcdcInputUndervoltageCountDbg = 0U;    /* 初始化时清零欠压连续计数诊断值，保证日志从确定状态开始。 */
    gDcdcInputVoltageStatsReadyDbg = false; /* 初始化时标记输入电压窗口未就绪，避免0V被当作运行最低电压。 */
    gDcdcInputCurrentCtrlFiltered = 0.0f;   /* 初始化时清零控制用输入电流滤波值，避免上电后继承旧运行数据。 */
    gDcdcInputCurrentCtrlFilterReady = false; /* 初始化时标记滤波器未就绪，下一次启动用首个有效ADC样本初始化。 */
    gDcdcCcEnterCount = 0U;       /* 初始化时清零CC进入确认计数，避免上一次运行残留影响首次状态切换。 */
    gDcdcCcExitCount = 0U;        /* 初始化时清零CC退出确认计数，保证CC/CV判断从确定状态开始。 */
    gDcdcStartupCvReadyCount = 0U; /* 初始化时清零启动CV完成计数，保证首次软启动必须重新连续确认。 */
    gDcdcStartupCcReadyCount = 0U; /* 初始化时清零启动CC完成计数，避免上电后继承异常状态。 */
    gDcmSlowVoltageTrim = 0.0f;  /* 初始化时清除DCM慢速扣减，保证每次上电从已知占空比状态开始。 */
    gDcdcPfmActive = false;      /* 初始化时退出PFM，避免上电后误跳脉冲影响软启动爬升。 */
    gDcdcPfmHardActive = false;  /* 初始化时退出硬PFM，避免上电后误保持连续关PWM状态。 */
    gDcdcPfmSkipTicks = 0U;      /* 初始化时清零PFM跳脉冲计数，保证首次进入PFM时节拍可预测。 */
    gDcdcPfmOverVoltageDbg = 0.0f; /* 初始化时清零PFM过压观察量，避免日志显示旧数据。 */
    gDutyPrevious = DUTY_MIN;    /* 初始化时复位duty限速记忆值，保证首次启动从最小占空比开始。 */
    gDcdcStartupInputPowerLimitW = DCDC_STARTUP_INPUT_POWER_INITIAL_W; /* 初始化时恢复启动功率保险值，下一次启动重新按电堆友好功率起步。 */
    DCDC_UpdateRunTargets(true); /* 初始化阶段立即接收外部有效目标；如果外部还未写入，则保留DCDC默认目标。 */
    duty_cycle = 0.0f;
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
        DCDC_ResetProtectionCounters();  /* 新启动从干净保护计数开始，避免上一次停机前的边缘计数影响本次启动。 */
        i_ref_ramped = 0.0f;

        DCDC_UpdateRunTargets(true); /* 启动前立即同步一次目标，保证软启动从当前上位机设置值开始爬坡。 */
        ADC_Process_DCDC_FastData(); /* 启动限流按当前输入电压换算，先刷新一次ADC，避免使用上一次运行残留采样。 */
        gDcdcStartupInputPowerLimitW = DCDC_STARTUP_INPUT_POWER_INITIAL_W; /* 每次启动先按24W保险功率起步，后续由ISR确认输入电压稳定后再慢慢放开。 */
        i_ref_target = DCDC_GetStartupInputCurrentLimit(DCDC_Voltage_IN) * 0.1f; // 从10%启动安全限流开始
        /* 重置积分器 */
        PID_ResetIntegral(&voltage_loop);
        PID_ResetIntegral(&current_loop);

        v_ref_soft = DCDC_Voltage_IN;
        v_in_previous = DCDC_Voltage_IN;
        skip_cnt = 0U;
        leb_last_i_input = DCDC_Current_IN;
        leb_i_input_ready = true;
        gDcdcLebHitCountDbg = 0U;          /* 每次启动重新统计LEB命中次数，避免旧窗口影响本次判断。 */
        gDcdcInputCurrentRawDbg = DCDC_Current_IN;  /* 启动前记录一次原始输入电流，便于首帧日志对齐现场。 */
        gDcdcInputCurrentCtrlDbg = DCDC_Current_IN; /* 启动前控制用电流等于当前可信采样，避免首帧显示0A。 */
        gDcdcLebPeakDeltaDbg = 0.0f;       /* 每次启动重新统计最大尖峰差值，方便判断本次采样噪声。 */
        gDcdcInputCurrentRawMinDbg = DCDC_Current_IN;  /* 启动前用当前采样初始化原始电流窗口下限。 */
        gDcdcInputCurrentRawMaxDbg = DCDC_Current_IN;  /* 启动前用当前采样初始化原始电流窗口上限。 */
        gDcdcInputCurrentCtrlMinDbg = DCDC_Current_IN; /* 启动前控制用电流尚未被LEB处理，先等于原始采样。 */
        gDcdcInputCurrentCtrlMaxDbg = DCDC_Current_IN; /* 启动前控制用电流尚未被LEB处理，先等于原始采样。 */
        gDcdcInputCurrentRawStepMaxDbg = 0.0f;         /* 每次启动重新统计单周期最大跳变。 */
        gDcdcInputCurrentRawPrevDbg = DCDC_Current_IN; /* 每次启动用当前采样作为跳变计算基准。 */
        gDcdcInputCurrentStatsReadyDbg = true;         /* 启动前已刷新ADC，可以作为本次窗口统计首个有效样本。 */
        gDcdcInputVoltageMinDbg = DCDC_Voltage_IN;     /* 每次启动用当前输入电压初始化最低值窗口，用于抓取本次运行中的瞬时跌落。 */
        gDcdcInputUndervoltageTripVinDbg = 0.0f;       /* 每次启动清零上一次欠压触发点，保证故障锁存值只属于本次运行。 */
        gDcdcInputUndervoltageCountDbg = 0U;           /* 每次启动清零欠压诊断计数，下一次欠压从0重新累计。 */
        gDcdcInputVoltageStatsReadyDbg = true;         /* 启动前已刷新ADC，可以作为本次输入电压窗口的首个有效样本。 */
        gDcdcInputCurrentCtrlFiltered = DCDC_Current_IN; /* 启动前用当前ADC样本初始化控制用滤波器，避免从0A慢慢追踪导致限流判断滞后。 */
        gDcdcInputCurrentCtrlFilterReady = true;         /* 启动阶段已经有一次有效ADC刷新，ISR首拍可直接从该样本继续滤波。 */
        gDcdcCcEnterCount = 0U;   /* 每次启动重新统计CC进入条件，避免上一次运行的计数导致刚启动就误进恒流。 */
        gDcdcCcExitCount = 0U;    /* 每次启动重新统计CC退出条件，保证启动后状态切换只由本次电流数据决定。 */
        gDcdcStartupCvReadyCount = 0U; /* 每次启动重新统计CV启动完成条件，避免旧运行残留导致提前退出STARTUP。 */
        gDcdcStartupCcReadyCount = 0U; /* 每次启动重新统计CC启动完成条件，保证带载启动由本次电流数据决定。 */
        gDcmSlowVoltageTrim = 0.0f; /* 每次启动前清除上一次轻载修正，避免旧值影响软启动爬升。 */
        gDcdcPfmActive = false;     /* 启动前清除上一次PFM状态；本次启动如果输出跑在软目标前面，会由STARTUP硬PFM重新置位。 */
        gDcdcPfmHardActive = false; /* 启动前清除上一次硬PFM状态，避免继承旧的连续关PWM状态。 */
        gDcdcPfmSkipTicks = 0U;     /* 启动前清零PFM计数，避免一上电就跳过PWM导致启动失败。 */
        gDcdcPfmOverVoltageDbg = 0.0f; /* 启动前清零PFM调试量，便于区分本次运行是否真正触发PFM。 */
        gDutyPrevious = DUTY_MIN;   /* 每次启动前复位duty限速起点，避免从上次运行占空比突跳。 */

        system_state = SYS_STARTUP;
        DCDC_LogStateChange(system_state, 11U);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0U); /* 启动PWM前先清零CCR，避免上一次运行残留占空比产生意外脉冲。 */
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);         /* CCR确认清零后再打开PWM输出，启动阶段由软启动重新拉升占空比。 */
        ADC_DCDC_PwmSyncStart(); /* PWM 已启动后再打开 ADC3 定相采样，确保 TIM3_CH4 触发来自真实 DCDC PWM 周期。 */

        HAL_TIM_Base_Start_IT(&htim5);
    }
}

void DCDC_SoftStop(void)
{
    if (system_state != SYS_IDLE && system_state != SYS_STOPPING)
    {
        system_state = SYS_STOPPING;
        DCDC_LogStateChange(system_state, 12U);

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
    DCDC_ResetProtectionCounters(); /* 立即停机时清零保护连续计数，下一次启动重新从0确认过压/过流/欠压。 */
    i_ref_target = 0.0f;
    skip_cnt = 0U;
    leb_last_i_input = 0.0f;
    leb_i_input_ready = false;
    gDcdcLebHitCountDbg = 0U;       /* 停止后清零LEB命中次数，避免停机后的日志误判为运行期尖峰。 */
    gDcdcInputCurrentRawDbg = 0.0f; /* 停止后清零原始电流调试值，下一次启动再重新采样。 */
    gDcdcInputCurrentCtrlDbg = 0.0f; /* 停止后清零控制用电流调试值，避免外部观察到旧值。 */
    gDcdcLebPeakDeltaDbg = 0.0f;    /* 停止后清零最大尖峰差值，保证下一次测试窗口独立。 */
    gDcdcInputCurrentRawMinDbg = 0.0f; /* 停止后清零原始电流窗口下限，避免停机后显示旧运行数据。 */
    gDcdcInputCurrentRawMaxDbg = 0.0f; /* 停止后清零原始电流窗口上限，下一次运行重新统计。 */
    gDcdcInputCurrentCtrlMinDbg = 0.0f; /* 停止后清零控制用电流窗口下限。 */
    gDcdcInputCurrentCtrlMaxDbg = 0.0f; /* 停止后清零控制用电流窗口上限。 */
    gDcdcInputCurrentRawStepMaxDbg = 0.0f; /* 停止后清零最大单周期跳变。 */
    gDcdcInputCurrentRawPrevDbg = 0.0f;    /* 停止后清零跳变计算基准。 */
    gDcdcInputCurrentStatsReadyDbg = false; /* 停止后标记统计未就绪，下一次启动重新初始化。 */
    gDcdcInputCurrentCtrlFiltered = 0.0f;   /* 停止后清零控制用输入电流滤波值，避免下次启动继承停机前负载状态。 */
    gDcdcInputCurrentCtrlFilterReady = false; /* 停止后标记滤波器未就绪，下次启动重新用ADC首样本初始化。 */
    gDcdcCcEnterCount = 0U;       /* 停止后清零CC进入确认计数，避免重新启动继承旧的限流边界判断。 */
    gDcdcCcExitCount = 0U;        /* 停止后清零CC退出确认计数，避免下一次运行状态机带旧计数。 */
    gDcdcStartupCvReadyCount = 0U; /* 停止后清零启动CV完成计数，下一次启动重新确认输出是否稳定接近目标。 */
    gDcdcStartupCcReadyCount = 0U; /* 停止后清零启动CC完成计数，避免保护停机后残留计数。 */
    gDcmSlowVoltageTrim = 0.0f; /* 停止后清除DCM慢速扣减，避免重新启动时继承轻载运行残留。 */
    gDcdcPfmActive = false;     /* 停止后退出PFM，保护关断或软停完成后不再保留跳脉冲状态。 */
    gDcdcPfmHardActive = false; /* 停止后退出硬PFM，保证下一次启动不会继承连续关PWM状态。 */
    gDcdcPfmSkipTicks = 0U;     /* 停止后清零PFM计数，保证下一次启动从确定状态开始。 */
    gDcdcPfmOverVoltageDbg = 0.0f; /* 停止后清零PFM观察量，避免SWO日志显示停机前的过压差。 */
    gDutyPrevious = DUTY_MIN;   /* 停止后复位duty限速记忆值，确保下次启动重新平滑爬升。 */
    gDcdcStartupInputPowerLimitW = DCDC_STARTUP_INPUT_POWER_INITIAL_W; /* 停止后恢复启动功率保险值，下一次启动重新从低功率保护电堆。 */
    i_ref_ramped = 0.0f;         /* 停止后清零斜坡电流，避免未等到下一次IDLE ISR时仍看到旧电流参考。 */
    duty_cycle = 0.0f;
}

#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
/**
 * @brief 更新 ADC3 PWM 定相采样相位扫描。
 * @param nowTick 当前 HAL 毫秒计数，用于计算每个相位的停留时间。
 * @retval 无。
 * @note 该函数只写 TIM3_CH4 比较值，TIM3_CH4 只作为 ADC3 触发源；不会修改 TIM3_CH3 DCDC 主 PWM 输出，也不会改变闭环控制输入。
 */
static void DCDC_UpdateAdc3PhaseScan(uint32_t nowTick)
{
    uint32_t elapsedMs = 0U;  /* 当前相位已停留时间，用于决定是否切到下一采样点。 */
    uint32_t phaseTicks = 0U; /* 当前写入 TIM3_CH4 的比较值，表示 ADC3 在 PWM 周期内的采样位置。 */

    if ((system_state == SYS_IDLE) || (system_state == SYS_STOPPING))
    {
        /* 停机或软停阶段不做相位扫描，避免停机后的旧ADC3样本被误认为有效采样点。 */
        gDcdcAdc3PhaseScanIndex = 0U;
        gDcdcAdc3PhaseScanStartTick = nowTick;
        gDcdcAdc3PhaseScanStarted = false;
        return;
    }

    if (gDcdcAdc3PhaseScanStarted == false)
    {
        /* DCDC刚启动时从第一个相位开始，保证每次复测的扫描顺序一致，便于对比现场日志。 */
        gDcdcAdc3PhaseScanIndex = 0U;
        gDcdcAdc3PhaseScanStartTick = nowTick;
        gDcdcAdc3PhaseScanStarted = true;
        phaseTicks = gDcdcAdc3PhaseScanTicks[gDcdcAdc3PhaseScanIndex];
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, phaseTicks);
        return;
    }

    elapsedMs = nowTick - gDcdcAdc3PhaseScanStartTick;
    if (elapsedMs >= DCDC_ADC3_PHASE_SCAN_DWELL_MS)
    {
        /* 每个相位跑够5秒后切到下一个相位；扫完最后一个后循环，方便长时间测试持续观察。 */
        gDcdcAdc3PhaseScanIndex++;
        if (gDcdcAdc3PhaseScanIndex >= DCDC_ADC3_PHASE_SCAN_COUNT)
        {
            gDcdcAdc3PhaseScanIndex = 0U;
        }

        gDcdcAdc3PhaseScanStartTick = nowTick;
        phaseTicks = gDcdcAdc3PhaseScanTicks[gDcdcAdc3PhaseScanIndex];
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, phaseTicks);
    }
}
#endif

/**
 * @brief DCDC低频调试日志任务。
 * @param 无。
 * @return 无。
 * @note 由系统100ms任务调用，内部按500ms节流；ADC3相位扫描只在这里低频切换TIM3_CH4触发点，禁止放入10kHz控制中断。
 */
void DCDC_DebugLogTask_100ms(void)
{
#if (SWO_LOG_DCDC_SNAPSHOT_ENABLE != 0U)
    static uint32_t lastLogTick = 0U; /* 上一次DCDC快照打印时间，用于把100ms调用降频到500ms输出。 */
    uint32_t nowTick = HAL_GetTick();
    float ctrlCurrentMinSnapshot = 0.0f; /* 本次500ms窗口内控制用输入电流最小值快照，单位A。 */
    float ctrlCurrentMaxSnapshot = 0.0f; /* 本次500ms窗口内控制用输入电流最大值快照，单位A。 */
    float inputVoltageMinSnapshot = 0.0f;       /* 本次500ms窗口内DCDC输入电压最小值快照，单位V。 */
    float inputUnderVoltageTripSnapshot = 0.0f; /* 最近一次DCDC输入欠压触发瞬间电压快照，单位V。 */
    uint16_t inputUnderVoltageCountSnapshot = 0U; /* 最近一次DCDC输入欠压连续计数快照，用于确认是否达到保护去抖次数。 */
#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
    uint16_t lebHitCountSnapshot = 0U; /* 本次500ms窗口内LEB命中次数快照，先拷贝再打印，避免打印过程中被ISR更新。 */
    float lebPeakDeltaSnapshot = 0.0f; /* 本次500ms窗口内最大电流尖峰差值快照，单位A。 */
    float rawCurrentMinSnapshot = 0.0f; /* 本次500ms窗口内原始输入电流最小值快照，单位A。 */
    float rawCurrentMaxSnapshot = 0.0f; /* 本次500ms窗口内原始输入电流最大值快照，单位A。 */
    float rawCurrentStepMaxSnapshot = 0.0f; /* 本次500ms窗口内原始输入电流最大单周期跳变快照，单位A。 */
#endif
#if (SWO_LOG_DCDC_PID_SNAPSHOT_ENABLE != 0U)
    float voltageLoopErrorSnapshot = 0.0f;           /* 电压环误差快照：目标电压减输出电压，用于判断积分是在欠压还是过压方向累积。 */
    float voltageLoopIntegralSnapshot = 0.0f;        /* 电压环积分项快照：只观察不修改，用于确认CC/CV切换时是否存在积分堆高。 */
    float effectiveInputCurrentLimitSnapshot = 0.0f; /* 当前有效输入限流快照：启动阶段为功率限流换算值，运行阶段为外部目标限流。 */
#endif
#if (SWO_LOG_DCDC_ADC_INJECTED_SNAPSHOT_ENABLE != 0U)
    float adcInjectedCurrentSnapshot = 0.0f; /* 2路注入采样输入电流快照，单位A，用于和普通DMA输入电流对比。 */
    float adcInjectedVoltageSnapshot = 0.0f; /* 2路注入采样输出电压快照，单位V，用于和普通DMA输出电压对比。 */
    uint32_t adcInjectedMissCountSnapshot = 0U;   /* 注入采样未完成或启动失败次数，用于判断ADC负载是否过高。 */
    bool adcInjectedValidSnapshot = false;        /* 注入采样有效标志，避免首帧还未完成时误判数据。 */
#endif
#if (SWO_LOG_DCDC_ADC3_PWM_SYNC_SNAPSHOT_ENABLE != 0U)
    ADC_DCDC_PwmSyncCompareStats_t adc3CompareStats = {0}; /* ADC2/ADC3 输入电流 500ms 窗口统计，只用于判断定相采样是否更稳。 */
    bool adc3CompareValidSnapshot = false;                  /* ADC2/ADC3 对比窗口有效标志，避免启动前或停机后误判残留值。 */
    uint16_t adc2InputCurrentRawSnapshot = 0U;               /* ADC2输入电流原始计数快照，用于0A/5A/10A三点校准。 */
    uint16_t adc3AverageCurrentRawSnapshot = 0U;             /* ADC3定相8点平均原始计数快照，用于对比ADC2零点和比例。 */
    bool adcCurrentRawValidSnapshot = false;                 /* ADC3平均原始计数有效标志，避免启动初期缓冲未满时误用。 */
#endif
#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
    uint32_t adc3PhaseTickSnapshot = 0U;    /* 当前ADC3采样相位比较值，用于把窗口统计结果和采样点对应起来。 */
    uint32_t adc3PhaseElapsedSnapshot = 0U; /* 当前相位已运行时间，用于判断是否已经越过切换后的丢弃窗口。 */
    uint8_t adc3PhaseIndexSnapshot = 0U;    /* 当前ADC3采样相位序号，用于日志里快速区分70/110/140/180/220。 */
    bool adc3PhaseSettledSnapshot = false;  /* 当前相位稳定标志：0表示刚切换相位，该窗口不要用于最终结论。 */
#endif

    /* 低频节流：现场只需要看趋势，不允许高频刷屏拖慢系统。 */
    if ((nowTick - lastLogTick) < DCDC_DEBUG_LOG_INTERVAL_MS)
    {
        return;
    }
    lastLogTick = nowTick;
#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
    if (gDcdcAdc3PhaseScanStarted == false)
    {
        /* 首次进入有效运行日志时先写入相位0，保证本次窗口后续都按已知采样点统计。 */
        DCDC_UpdateAdc3PhaseScan(nowTick);
    }
    adc3PhaseIndexSnapshot = gDcdcAdc3PhaseScanIndex;
    if (adc3PhaseIndexSnapshot >= DCDC_ADC3_PHASE_SCAN_COUNT)
    {
        adc3PhaseIndexSnapshot = 0U;
    }
    adc3PhaseTickSnapshot = gDcdcAdc3PhaseScanTicks[adc3PhaseIndexSnapshot];
    adc3PhaseElapsedSnapshot = gDcdcAdc3PhaseScanStarted ? (nowTick - gDcdcAdc3PhaseScanStartTick) : 0U;
    adc3PhaseSettledSnapshot = ((gDcdcAdc3PhaseScanStarted != false) &&
                                (adc3PhaseElapsedSnapshot > DCDC_ADC3_PHASE_SCAN_SETTLE_MS));
#endif
    ctrlCurrentMinSnapshot = gDcdcInputCurrentCtrlMinDbg;
    ctrlCurrentMaxSnapshot = gDcdcInputCurrentCtrlMaxDbg;
    inputVoltageMinSnapshot = gDcdcInputVoltageMinDbg;
    inputUnderVoltageTripSnapshot = gDcdcInputUndervoltageTripVinDbg;
    inputUnderVoltageCountSnapshot = gDcdcInputUndervoltageCountDbg;
#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
    lebHitCountSnapshot = gDcdcLebHitCountDbg;
    lebPeakDeltaSnapshot = gDcdcLebPeakDeltaDbg;
    rawCurrentMinSnapshot = gDcdcInputCurrentRawMinDbg;
    rawCurrentMaxSnapshot = gDcdcInputCurrentRawMaxDbg;
    rawCurrentStepMaxSnapshot = gDcdcInputCurrentRawStepMaxDbg;
#endif
#if (SWO_LOG_DCDC_PID_SNAPSHOT_ENABLE != 0U)
    voltageLoopErrorSnapshot = gDcdcTargetVoltage - DCDC_Voltage_OUT;
    voltageLoopIntegralSnapshot = voltage_loop.integral;
    effectiveInputCurrentLimitSnapshot = (system_state == SYS_STARTUP)
                                             ? DCDC_GetStartupInputCurrentLimit(DCDC_Voltage_IN)
                                             : gDcdcInputCurrentLimit;
#endif
#if (SWO_LOG_DCDC_ADC_INJECTED_SNAPSHOT_ENABLE != 0U)
    adcInjectedValidSnapshot = ADC_Get_DCDC_InjectedSnapshot(&adcInjectedCurrentSnapshot,
                                                            &adcInjectedVoltageSnapshot,
                                                            NULL,
                                                            &adcInjectedMissCountSnapshot);
#endif
#if (SWO_LOG_DCDC_ADC3_PWM_SYNC_SNAPSHOT_ENABLE != 0U)
    adc3CompareValidSnapshot = ADC_GetAndReset_DCDC_PwmSyncCompareStats(&adc3CompareStats);
    adcCurrentRawValidSnapshot = ADC_Get_DCDC_InputCurrentRawCounts(&adc2InputCurrentRawSnapshot,
                                                                    NULL,
                                                                    &adc3AverageCurrentRawSnapshot);
#endif

/* 输入/输出主电气量，统一放大10倍输出，便于SWO文本里直接看0.1单位。 */
#if (SWO_LOG_DCDC_BASIC_SNAPSHOT_ENABLE != 0U)
    SWO_LogEventI32("DCDC",
                    "vin10",
                    (int32_t)(DCDC_Voltage_IN * 10.0f),
                    (int32_t)(DCDC_Current_IN * 10.0f),
                    (int32_t)(DCDC_Voltage_OUT * 10.0f));

    /* 输入欠压诊断：a=500ms窗口最低输入电压0.1V，b=欠压连续计数，c=最近一次欠压触发瞬间电压0.1V。 */
    SWO_LogEventI32("DCDC",
                    "uvIn10",
                    (int32_t)(inputVoltageMinSnapshot * 10.0f),
                    (int32_t)inputUnderVoltageCountSnapshot,
                    (int32_t)(inputUnderVoltageTripSnapshot * 10.0f));
#endif

#if (SWO_LOG_DCDC_ADC_INJECTED_SNAPSHOT_ENABLE != 0U)
    /* ADC注入采样对比：reg为普通DMA当前值，inj为2路注入采样值，valid用于确认首帧是否已经有效。 */
    SWO_LogEventI32("DCDC",
                    "adcInj10",
                    (int32_t)(DCDC_Current_IN * 10.0f),
                    (int32_t)(adcInjectedCurrentSnapshot * 10.0f),
                    (int32_t)adcInjectedValidSnapshot);

    /* ADC注入采样健康度：regV/injV按0.1V输出，miss用于观察注入转换是否被ADC负载拖慢。 */
    SWO_LogEventI32("DCDC",
                    "adcInjV10",
                    (int32_t)(DCDC_Voltage_OUT * 10.0f),
                    (int32_t)(adcInjectedVoltageSnapshot * 10.0f),
                    (int32_t)adcInjectedMissCountSnapshot);
#endif

#if (SWO_LOG_DCDC_ADC3_PWM_SYNC_SNAPSHOT_ENABLE != 0U)
    /* ADC2 输入电流窗口统计：min/max看抖动范围，step看相邻采样最大跳变，全部按0.1A输出。 */
#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
    /* ADC3采样相位标记：a为TIM3_CH4比较值，b为相位序号，c=1表示已过切换稳定时间。 */
    SWO_LogEventI32("DCDC",
                    "adcPhase",
                    (int32_t)adc3PhaseTickSnapshot,
                    (int32_t)adc3PhaseIndexSnapshot,
                    (int32_t)adc3PhaseSettledSnapshot);
#endif

    SWO_LogEventI32("DCDC",
                    "adc2Win10",
                    (int32_t)(adc3CompareStats.adc2_min_a * 10.0f),
                    (int32_t)(adc3CompareStats.adc2_max_a * 10.0f),
                    (int32_t)(adc3CompareStats.adc2_step_max_a * 10.0f));

    /* ADC3 定相输入电流窗口统计：和 adc2Win10 同口径，便于直接对比定相采样是否降低噪声。 */
    SWO_LogEventI32("DCDC",
                    "adc3Win10",
                    (int32_t)(adc3CompareStats.adc3_min_a * 10.0f),
                    (int32_t)(adc3CompareStats.adc3_max_a * 10.0f),
                    (int32_t)(adc3CompareStats.adc3_step_max_a * 10.0f));

    /* ADC2/ADC3 对比摘要：diff为两路最大绝对差，cnt为本窗口样本数，valid=1才说明窗口有效。 */
    SWO_LogEventI32("DCDC",
                    "adcCmp10",
                    (int32_t)(adc3CompareStats.diff_abs_max_a * 10.0f),
                    (int32_t)adc3CompareStats.sample_count,
                    (int32_t)adc3CompareValidSnapshot);

    /* 输入电流原始ADC计数：a=ADC2普通DMA，b=ADC3定相8点平均，c=ADC3平均是否有效；用于0A/5A/10A校准。 */
    SWO_LogEventI32("DCDC",
                    "adcRaw",
                    (int32_t)adc2InputCurrentRawSnapshot,
                    (int32_t)adc3AverageCurrentRawSnapshot,
                    (int32_t)adcCurrentRawValidSnapshot);
#endif

#if (SWO_LOG_DCDC_ADC3_PHASE_SCAN_ENABLE != 0U)
    /* 本窗口统计和相位标记输出完成后再判断是否切换相位，避免把上一相位统计误标到下一相位。 */
    DCDC_UpdateAdc3PhaseScan(nowTick);
#endif

#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
    /* 闭环参考和当前计算占空比：PFM跳脉冲时实际PWM可能为0，因此该值只表示控制环本周期算出的duty。 */
    SWO_LogEventI32("DCDC",
                    "ref10",
                    (int32_t)(i_ref_target * 10.0f),
                    (int32_t)(i_ref_ramped * 10.0f),
                    (int32_t)(duty_cycle * 10000.0f));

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
#endif

#if (SWO_LOG_DCDC_PID_SNAPSHOT_ENABLE != 0U)
    /* 电压环积分诊断：err为电压误差，int为积分项，lim为当前有效限流，三者均按0.1单位输出，方便判断是否需要后续抗积分饱和。 */
    SWO_LogEventI32("DCDC",
                    "vpi10",
                    (int32_t)(voltageLoopErrorSnapshot * 10.0f),
                    (int32_t)(voltageLoopIntegralSnapshot * 10.0f),
                    (int32_t)(effectiveInputCurrentLimitSnapshot * 10.0f));

    /* 电压环输出诊断：tar为电压环目标电流，ramp为斜率限制后的目标电流，state用于对齐CC/CV/STARTUP状态。 */
    SWO_LogEventI32("DCDC",
                    "vpiRef10",
                    (int32_t)(i_ref_target * 10.0f),
                    (int32_t)(i_ref_ramped * 10.0f),
                    (int32_t)system_state);
#endif

#if (SWO_LOG_DCDC_BASIC_SNAPSHOT_ENABLE != 0U)
    /* 输入电流采样可信度：raw为ADC原始值，ctrl为LEB后控制用值，last为上一可信值，全部按0.1A输出。 */
    SWO_LogEventI32("DCDC",
                    "cur10",
                    (int32_t)(gDcdcInputCurrentRawDbg * 10.0f),
                    (int32_t)(gDcdcInputCurrentCtrlDbg * 10.0f),
                    (int32_t)(leb_last_i_input * 10.0f));
#endif

#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
    /* LEB窗口统计：hit为500ms内命中次数，peak为最大尖峰差值0.1A，skip为当前保持计数。 */
    SWO_LogEventI32("DCDC",
                    "leb",
                    (int32_t)lebHitCountSnapshot,
                    (int32_t)(lebPeakDeltaSnapshot * 10.0f),
                    (int32_t)skip_cnt);
#endif
    gDcdcLebHitCountDbg = 0U;    /* 打印后重新开始下一个500ms窗口，便于观察每个窗口内噪声强弱。 */
    gDcdcLebPeakDeltaDbg = 0.0f; /* 打印后清零峰值，下一窗口重新记录最大尖峰。 */

#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
    /* 原始输入电流窗口统计：min/max反映固定负载下采样范围，step反映相邻10kHz样本最大跳变。 */
    SWO_LogEventI32("DCDC",
                    "curWin10",
                    (int32_t)(rawCurrentMinSnapshot * 10.0f),
                    (int32_t)(rawCurrentMaxSnapshot * 10.0f),
                    (int32_t)(rawCurrentStepMaxSnapshot * 10.0f));
#endif

#if (SWO_LOG_DCDC_BASIC_SNAPSHOT_ENABLE != 0U)
    /* 控制用输入电流窗口统计：用于判断LEB后电流范围是否比原始ADC更稳定。 */
    SWO_LogEventI32("DCDC",
                    "curCtl10",
                    (int32_t)(ctrlCurrentMinSnapshot * 10.0f),
                    (int32_t)(ctrlCurrentMaxSnapshot * 10.0f),
                    (int32_t)system_state);
#endif
    gDcdcInputCurrentStatsReadyDbg = false;  /* 打印后重新开一个500ms统计窗口，避免不同测试阶段混在一起。 */
    gDcdcInputCurrentRawStepMaxDbg = 0.0f;   /* 打印后清零最大跳变，下一窗口重新统计。 */
    gDcdcInputVoltageStatsReadyDbg = false;  /* 打印后重新开一个500ms输入电压窗口，下一窗口继续抓最低输入跌落。 */

#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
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
#endif

#if (SWO_LOG_DCDC_BASIC_SNAPSHOT_ENABLE != 0U)
    /* 状态和故障码：用于和系统状态机、保护链日志对齐。 */
    SWO_LogEventI32("DCDC",
                    "state",
                    (int32_t)system_state,
                    (int32_t)g_sys_data.is_dcm,
                    (int32_t)g_sys_data.error_code);
#endif

#if (SWO_LOG_DCDC_VERBOSE_SNAPSHOT_ENABLE != 0U)
    /* CC/CV切换确认计数：enter/exit越界或长期不清零时，说明状态机判断条件需要继续看现场数据。 */
    SWO_LogEventI32("DCDC",
                    "ccCnt",
                    (int32_t)gDcdcCcEnterCount,
                    (int32_t)gDcdcCcExitCount,
                    (int32_t)system_state);
#endif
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
    DCDC_ResetProtectionCounters(); /* 保护强关断后清零连续计数，故障复位再启动时必须重新累计保护条件。 */
    gDcdcCcEnterCount = 0U; /* 保护关断后清零CC进入确认计数，避免故障复位后的状态机继承异常前的判断。 */
    gDcdcCcExitCount = 0U;  /* 保护关断后清零CC退出确认计数，保证下一次启动重新确认CC/CV边界。 */
    gDcdcStartupCvReadyCount = 0U; /* 保护关断后清零启动CV完成计数，避免故障前的启动进度污染下一次启动。 */
    gDcdcStartupCcReadyCount = 0U; /* 保护关断后清零启动CC完成计数，保证故障复位后重新判断输入限流边界。 */

    // 4. 系统层：切换局部状态机（如果有的话）
    system_state = SYS_IDLE;
    DCDC_LogStateChange(system_state, 10U);
}

/**
 * @brief 关闭 DCDC PWM 输出。
 * @param 无。
 * @retval 无。
 * @note 所有保护、待机和停止路径都通过该函数把功率 PWM 占空比归零；同时停止 ADC3 定相采样触发，避免停机后继续记录旧相位数据。
 */
void PWM_Disable(void)
{
    ADC_DCDC_PwmSyncStop(); /* PWM 关闭时同步停掉 TIM3_CH4/ADC3 诊断采样，避免停机后仍有注入转换。 */
    //  HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_3);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);
}
