#include "ADC_Driver.h"
#include "sys_ctrl.h"
/**********************************************************获取电堆电瓶电压电流值-DMA-start-***********************************************************/

/**
 ******************************************************************************
 * @file   ADC_Driver.c
 * @author  chenqianjin
 * @version V1.0.0
 * @date    11-25-2025
 * @brief   adc值处理.
 ******************************************************************************
 */

#define ADC1_CHANNEL_COUNT 4
#define ADC2_CHANNEL_COUNT 4
#define ADC_FILTER_BUFFER_SIZE 8 //(ADC1_CHANNEL_COUNT + ADC2_CHANNEL_COUNT)

/**
 * @brief adc原始值滤波系数，一阶低通滤波，范围: 0~1
 * */
#define ALPHA 0.02f // 0.1f
#define ADC_SYSTEM_SLOW_ALPHA 0.2f
#define ADC_NTC_RAW_MIN 1.0f
#define ADC_NTC_PULLUP_KOHM_FACTOR 6204.54f
#define ADC_NTC_SERIES_KOHM 11.0f
#define ADC_NTC_R0_OHM 10000.0f
#define ADC_NTC_T0_K 298.15f
#define ADC_NTC_B_VALUE 3950.0f
#define ADC_PRESSURE_SCALE_KPA 0.10072f
#define ADC_PRESSURE_OFFSET_KPA 18.75f
#define ADC_SENSOR_INVALID_TEMP_C 200.0f

/* ADC 参考电压，进氢压力传感器自检电压缓存按该值从原始码换算。 */
#define ADC_RAW_REF_V 5.0f

/* 12bit ADC 满量程原始码，用于把原始采样值换算为传感器输出电压。 */
#define ADC_RAW_FULL_SCALE 4095.0f
#define ADC_VOLTAGE_SCALE_V 0.03164f
#define ADC_CURRENT_SCALE_A 0.008059f
#define ADC_ADC2_RAW_INDEX(channel) ((uint8_t)((channel) - ADC1_CHANNEL_COUNT))
/* DCDC 注入采样输入电流所在 Rank：与 adc.c 中 ADC_CHANNEL_10 的注入配置保持一致。 */
#define ADC_DCDC_INJECTED_CURRENT_RANK ADC_INJECTED_RANK_1

/* DCDC 注入采样输出电压所在 Rank：与 adc.c 中 ADC_CHANNEL_9 的注入配置保持一致。 */
#define ADC_DCDC_INJECTED_VOLTAGE_RANK ADC_INJECTED_RANK_2

/* DCDC ADC2 注入采样总开关：当前改用 ADC3 做 PWM 定相验证，ADC2 注入路径默认关闭，避免干扰原 DMA 采样。 */
#define ADC_DCDC_INJECTED_SAMPLE_ENABLE 0U

/* DCDC ADC3 PWM 定相采样总开关：置0可一键回退到原 ADC2 DMA 采样诊断，不影响 DCDC 控制。 */
#define ADC_DCDC_PWM_SYNC_SAMPLE_ENABLE 1U

/* DCDC ADC3 PWM 定相 DMA 缓冲长度：保存最近8个PWM周期输入电流样本，供10kHz控制中断计算短窗口平均值。 */
#define ADC_DCDC_PWM_SYNC_DMA_LENGTH 8U

/* DCDC ADC3 PWM 定相平均值有效门限：必须等8点缓冲填满后才给控制环使用，避免启动首拍零值参与控制。 */
#define ADC_DCDC_PWM_SYNC_AVG_VALID_COUNT ADC_DCDC_PWM_SYNC_DMA_LENGTH

/* 电堆输入电压保护中值窗口长度：8点中值用于削掉单点毛刺，不改变 DCDC 原始控制采样。 */
#define ADC_STACK_VOLT_PROT_MEDIAN_WINDOW 8U

/* ACC 点火输入使用 PA3/ADC1_IN3，外部 50V 点火线需先分压到 3.3V 以内。 */
#define ADC_ACC_INPUT_INDEX ADC_ACC_INPUT

/* ACC 判定打开的 ADC 原始码门限：50V 经 220k/12k 分压约为 2.6V，门限留足低压余量。 */
#define ADC_ACC_ON_RAW_MIN 2000U

/* ACC 判定关闭的 ADC 原始码门限：低于该值才允许从 ON 消抖到 OFF，避免边界抖动。 */
#define ADC_ACC_OFF_RAW_MAX 1600U

/* ACC 消抖默认连续次数：上层传 0 时按 1 次处理，避免接口被误用后永远不更新。 */
#define ADC_ACC_DEFAULT_CYCLE 1U

/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/

float stackVoltProtV = 0.0f; /* 电堆输入电压保护专用值，单位 V；外部保护读该值，DCDC 控制仍读 DCDC_Voltage_IN。 */

/**
 * @brief adc1原始值,包含从上板传感器获取的电压电流4个原始值,0-3
 * values[0-3] : 0:电堆温度ADC原始值， 1:环境温度ADC原始值，2:进氢压力ADC原始值，3:ACC点火输入ADC原始值
 */
static uint16_t adc1DmaRawValues[ADC1_CHANNEL_COUNT];

/**
 * @brief adc2原始值,包含从底板电瓶电堆获取的电压电流4个原始值,4-7
 * values[0-3] : 4:电堆电压ADC原始值，5:电瓶电压ADC原始值，6:电堆电流ADC原始值，7:电瓶电流ADC原始值
 */
static uint16_t adc2DmaRawValues[ADC2_CHANNEL_COUNT];

/* DCDC 控制专用注入采样值：当前只用于 SWO 对比验证，不直接参与闭环控制。 */
static float adcDcdcInjectedCurrentInA = 0.0f;

/* DCDC 控制专用注入采样值：输出电压用于验证短窗口采样和普通 DMA 采样的差异。 */
static float adcDcdcInjectedVoltageOutV = 0.0f;

/* DCDC 注入采样有效标志：至少完成过一次两路注入转换后置 true。 */
static bool adcDcdcInjectedValid = false;

/* DCDC 注入采样启动标志：避免在首帧未启动前误统计超时。 */
static bool adcDcdcInjectedStarted = false;

/* DCDC 注入采样成功次数：用于 SWO 判断注入采样是否持续刷新。 */
static uint32_t adcDcdcInjectedSampleCount = 0U;

/* DCDC 注入采样未完成或启动失败次数：用于判断 ADC2 是否被 DMA/注入采样占用过重。 */
static uint32_t adcDcdcInjectedMissCount = 0U;

/* DCDC ADC3 PWM 定相输入电流最新采样值：用于诊断快照；控制环优先使用8点平均值。 */
static float adcDcdcPwmSyncCurrentInA = 0.0f;

/* DCDC ADC3 PWM 定相输入电流8点平均值：用于降低单个PWM相位电流毛刺对10kHz电流环的影响。 */
static float adcDcdcPwmSyncAverageInA = 0.0f;

/* DCDC ADC3 PWM 定相 DMA 原始缓冲：DMA2_Stream1循环写入最近8个PWM周期的输入电流原始值。 */
static uint16_t adcDcdcPwmSyncRawValues[ADC_DCDC_PWM_SYNC_DMA_LENGTH] = {0U};

/* DCDC ADC3 PWM 定相 DMA 最近原始值：用于低频诊断接口观察ADC3是否仍在刷新。 */
static uint16_t adcDcdcPwmSyncRawValue = 0U;

/* DCDC ADC3 PWM 定相8点平均原始值：用于0A/5A/10A实测校准电流零点和比例系数。 */
static uint16_t adcDcdcPwmSyncAverageRawValue = 0U;

/* DCDC ADC3 PWM 定相采样有效标志：至少完成过一次 TIM3_CH4 触发采样后置 true。 */
static bool adcDcdcPwmSyncValid = false;

/* DCDC ADC3 PWM 定相平均值有效标志：8点缓冲填满后置 true，控制环拿不到时回退ADC2原始电流。 */
static bool adcDcdcPwmSyncAverageValid = false;

/* DCDC ADC3 PWM 定相采样启动标志：避免停机或未启动时误读旧采样。 */
static bool adcDcdcPwmSyncStarted = false;

/* DCDC ADC3 PWM 定相采样成功次数：用于确认 TIM3_CH4 触发和 ADC3 转换是否持续刷新。 */
static uint32_t adcDcdcPwmSyncSampleCount = 0U;

/* DCDC ADC3 PWM 定相采样未就绪次数：用于判断 ADC3 是否没有收到触发或转换状态异常。 */
static uint32_t adcDcdcPwmSyncMissCount = 0U;

/* 电堆输入电压保护中值缓存：保存最近8个快速采样电压值，只用于外部保护抗毛刺。 */
static float stackVoltProtSamples[ADC_STACK_VOLT_PROT_MEDIAN_WINDOW] = {0.0f};

/* 电堆输入电压保护中值缓存写入位置，按环形方式覆盖旧样本。 */
static uint8_t stackVoltProtIndex = 0U;

/* 电堆输入电压保护中值缓存有效样本数，启动初期未满8点时用原始值兜底。 */
static uint8_t stackVoltProtCount = 0U;

/* DCDC ADC2/ADC3 输入电流对比统计窗口：只用于低频 SWO 诊断，不参与控制和保护。 */
static ADC_DCDC_PwmSyncCompareStats_t adcDcdcPwmSyncCompareStats = {0};

/* DCDC ADC2/ADC3 对比统计上一拍 ADC2 输入电流：用于计算相邻采样最大跳变。 */
static float adcDcdcPwmSyncLastAdc2CurrentInA = 0.0f;

/* DCDC ADC2/ADC3 对比统计上一拍 ADC3 输入电流：用于计算定相采样自身的最大跳变。 */
static float adcDcdcPwmSyncLastAdc3CurrentInA = 0.0f;

/* DCDC ADC2/ADC3 对比统计上一拍有效标志：首个样本不计算跳变，避免把启动初值算进噪声。 */
static bool adcDcdcPwmSyncCompareLastReady = false;

/**
 * @brief 把dma里的数据整合在一起
 */
static float adcAllValues[ADC_FILTER_BUFFER_SIZE];

/**
 * @brief 转换成实际物理量后的值
 */
static float adcPhysicalValues[ADC_FILTER_BUFFER_SIZE];

/**
 * @brief 实际物理量滤波后的值
 */
static float adcPhysicalFilteredValues[ADC_FILTER_BUFFER_SIZE];

/* ACC 稳定状态缓存：true 表示点火线已连续满足打开条件，false 表示未打开或已关闭。 */
static bool accStableOn = false;

/* ACC 打开方向消抖计数：连续满足打开门限时累加，达到 cycle 后确认打开。 */
static uint16_t accOnCnt = 0U;

/* ACC 关闭方向消抖计数：连续满足关闭门限时累加，达到 cycle 后确认关闭。 */
static uint16_t accOffCnt = 0U;

/**
 * @brief 计算短窗口电压中值。
 * @param samples 输入采样数组，不能为 NULL。
 * @param count 有效采样数量，范围 1 到 ADC_STACK_VOLT_PROT_MEDIAN_WINDOW。
 * @return 中值电压，单位 V；偶数个样本时取中间两个样本平均值。
 * @note 本函数只处理 8 点以内的小窗口，使用插入排序保持逻辑直观，避免引入复杂滤波状态。
 */
static float ADC_CalcStackVoltMedian(const float *samples, uint8_t count)
{
	float sorted[ADC_STACK_VOLT_PROT_MEDIAN_WINDOW] = {0.0f};
	uint8_t i;
	uint8_t j;

	if ((samples == NULL) || (count == 0U) || (count > ADC_STACK_VOLT_PROT_MEDIAN_WINDOW))
	{
		/* 入参异常时返回 0V，让调用侧保持当前保护值，不在这里静默访问越界。 */
		return 0.0f;
	}

	for (i = 0U; i < count; i++)
	{
		sorted[i] = samples[i];
	}

	for (i = 1U; i < count; i++)
	{
		float key = sorted[i];
		j = i;
		while ((j > 0U) && (sorted[(uint8_t)(j - 1U)] > key))
		{
			/* 8 点小数组用插入排序，代码路径固定且容易审查。 */
			sorted[j] = sorted[(uint8_t)(j - 1U)];
			j--;
		}
		sorted[j] = key;
	}

	if ((count & 1U) == 0U)
	{
		uint8_t upperIndex = (uint8_t)(count / 2U);
		uint8_t lowerIndex = (uint8_t)(upperIndex - 1U);

		/* 8 点窗口没有唯一中间值，取第4和第5个排序样本的平均值。 */
		return (sorted[lowerIndex] + sorted[upperIndex]) * 0.5f;
	}

	return sorted[(uint8_t)(count / 2U)];
}

/**
 * @brief 更新电堆输入电压保护专用中值。
 * @param rawVoltageV 本次 ADC 快速采样换算后的电堆输入电压，单位 V。
 * @return 无。
 * @note 只更新 stackVoltProtV；DCDC_Voltage_IN 保持原始换算值，避免影响 DCDC 控制和内部保护。
 */
static void ADC_UpdateStackVoltProtV(float rawVoltageV)
{
	stackVoltProtSamples[stackVoltProtIndex] = rawVoltageV;
	stackVoltProtIndex++;
	if (stackVoltProtIndex >= ADC_STACK_VOLT_PROT_MEDIAN_WINDOW)
	{
		/* 环形写入最近8点，旧样本自动被覆盖。 */
		stackVoltProtIndex = 0U;
	}

	if (stackVoltProtCount < ADC_STACK_VOLT_PROT_MEDIAN_WINDOW)
	{
		/* 启动初期缓存未满时按已有样本计算，避免保护值长期停在 0V。 */
		stackVoltProtCount++;
	}

	stackVoltProtV = ADC_CalcStackVoltMedian(stackVoltProtSamples, stackVoltProtCount);
}

/**
 * @brief  开启adc1,2 DMA传输
 */
void ADC_Processor_Init(void)
{

	HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc1DmaRawValues, ADC1_CHANNEL_COUNT);
	HAL_ADC_Start_DMA(&hadc2, (uint32_t *)adc2DmaRawValues, ADC2_CHANNEL_COUNT);

	// 等待第一次采样完成
	HAL_Delay(10);

	ADC_Process_SystemSlowData();
}

/**
 * @brief  整合ADC原始值
 */
void ADC_AllADC_RawData(void)
{
	for (int i = 0; i < ADC_FILTER_BUFFER_SIZE; i++)
	{
		if (i < 4)
			adcAllValues[i] = adc1DmaRawValues[i];
		else
			adcAllValues[i] = adc2DmaRawValues[i - 4];
	}
}

/**
 * @brief  ntc电阻计算
 * 电堆温度和环境温度
 * -40 ~ 150℃
 */
void ADC_Calculate_NTCTemp(void)
{

#if 0
    double _rntc_stack = 0.0, _rntc_environment = 0.0;
    double _stack_temp = 0.0, _environment_temp = 0.0;
	
	  _rntc_stack = (6204.54/ adc1DmaRawValues[0]) - 11 - 3 ;            // 3 是偏移数
	  _rntc_environment = (6204.54 / adc1DmaRawValues[1]) - 11- 3  ;
	
	  const float R0 = 10000.0f;   // NTC 标称阻值 10kΩ
    const float T0 = 298.15f;    // 25°C 转为开尔文
    const float B   = 3950.0f;    // B 值

    // 转换为摄氏度
	  adcPhysicalValues[0]  =  (1.0f / ( (1.0f / T0) + (1.0f / B) * logf((_rntc_stack * 1000.0) / R0) )) - 273.15;
	  adcPhysicalValues[1]  =  (1.0f / ( (1.0f / T0) + (1.0f / B) * logf((_rntc_environment * 1000.0) / R0) )) - 273.15;

#else
	float _rntc_stack = 0.0f, _rntc_environment = 0.0f;

	_rntc_stack = (6204.54f / adcAllValues[ADC_STACK_TEMP]) - 11;
	_rntc_environment = (6204.54f / adcAllValues[ADC_ENV_TEMP]) - 11;

	const float R0 = 10000.0f; // NTC 标称阻值 10kΩ
	const float T0 = 298.15f;  // 25°C 转为开尔文
	const float B = 3950.0f;   // B 值

	// 转换为摄氏度
	adcPhysicalValues[ADC_STACK_TEMP] = (1.0f / ((1.0f / T0) + (1.0f / B) * logf((_rntc_stack * 1000.0f) / R0))) - 273.15f;
	adcPhysicalValues[ADC_ENV_TEMP] = (1.0f / ((1.0f / T0) + (1.0f / B) * logf((_rntc_environment * 1000.0f) / R0))) - 273.15f;
#endif
}

/**
 * @brief  电堆电瓶电压计算
 */
void ADC_Calculate_Voltage(void)
{
	adcPhysicalValues[ADC_STACK_VOLTAGE] = adcAllValues[ADC_STACK_VOLTAGE] * ADC_VOLTAGE_SCALE_V;
	adcPhysicalValues[ADC_BATTERY_VOLTAGE] = adcAllValues[ADC_BATTERY_VOLTAGE] * ADC_VOLTAGE_SCALE_V;
}

/**
 * @brief  电堆电瓶电流计算
 */
void ADC_Calculate_Current(void)
{
	// 0.005R
	adcPhysicalValues[ADC_STACK_CURRENT] = adcAllValues[ADC_STACK_CURRENT] * ADC_CURRENT_SCALE_A;
	adcPhysicalValues[ADC_BATTERY_CURRENT] = adcAllValues[ADC_BATTERY_CURRENT] * ADC_CURRENT_SCALE_A;
}

/**
 * @brief  压力计算
 */
void ADC_Calculate_Pressure(void)
{
	// 进氢压力
	adcPhysicalValues[ADC_H2_INLET_PRESSURE] = 0.10072f * adcAllValues[ADC_H2_INLET_PRESSURE] + 18.75f;
	/* PA3 已改为 ACC 点火输入，不再按压力传感器换算；这里保留原始码缓存，避免旧全量入口读到未更新值。 */
	adcPhysicalValues[ADC_ACC_INPUT] = adcAllValues[ADC_ACC_INPUT];
}

void ADC_Apply_Filter(void)
{
	adcPhysicalFilteredValues[ADC_STACK_TEMP] = ALPHA * adcPhysicalValues[ADC_STACK_TEMP] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_STACK_TEMP];
	adcPhysicalFilteredValues[ADC_ENV_TEMP] = ALPHA * adcPhysicalValues[ADC_ENV_TEMP] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_ENV_TEMP];
	adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE] = ALPHA * adcPhysicalValues[ADC_H2_INLET_PRESSURE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE];
	adcPhysicalFilteredValues[ADC_ACC_INPUT] = ALPHA * adcPhysicalValues[ADC_ACC_INPUT] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_ACC_INPUT];
	adcPhysicalFilteredValues[ADC_STACK_VOLTAGE] = ALPHA * adcPhysicalValues[ADC_STACK_VOLTAGE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_STACK_VOLTAGE];	   // 电堆电压
	adcPhysicalFilteredValues[ADC_BATTERY_VOLTAGE] = ALPHA * adcPhysicalValues[ADC_BATTERY_VOLTAGE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_BATTERY_VOLTAGE]; // 电瓶电压
	adcPhysicalFilteredValues[ADC_STACK_CURRENT] = ALPHA * adcPhysicalValues[ADC_STACK_CURRENT] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_STACK_CURRENT];	   // 电堆电流
	adcPhysicalFilteredValues[ADC_BATTERY_CURRENT] = ALPHA * adcPhysicalValues[ADC_BATTERY_CURRENT] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_BATTERY_CURRENT]; // 电瓶电流
}

/**
 * @brief 处理 DCDC 控制专用 ADC 注入采样。
 * @param 无。
 * @retval 无。
 * @note 由 DCDC 10kHz 控制中断调用；本函数只读取上一帧结果并启动下一帧，避免在中断里阻塞等待 ADC。
 */
void ADC_Process_DCDC_InjectedData(void)
{
	if (ADC_DCDC_INJECTED_SAMPLE_ENABLE == 0U)
	{
		/* 安全回退：关闭注入采样时不启动 ADC 插队转换，原四路 DMA 链路保持原样运行。 */
		return;
	}

	if (adcDcdcInjectedStarted == false)
	{
		/* 首次进入时只启动一帧注入采样，下一次 10kHz 中断再读取，避免阻塞当前控制周期。 */
		if (HAL_ADCEx_InjectedStart(&hadc2) == HAL_OK)
		{
			adcDcdcInjectedStarted = true;
		}
		else
		{
			adcDcdcInjectedMissCount++;
		}
		return;
	}

	if (__HAL_ADC_GET_FLAG(&hadc2, ADC_FLAG_JEOC) != RESET)
	{
		uint32_t injectedCurrentRaw = 0U;
		uint32_t injectedVoltageRaw = 0U;

		/* 注入组完成后一次性读取两路结果；Rank 顺序必须与 adc.c 的注入配置保持一致。 */
		injectedCurrentRaw = HAL_ADCEx_InjectedGetValue(&hadc2, ADC_DCDC_INJECTED_CURRENT_RANK);
		injectedVoltageRaw = HAL_ADCEx_InjectedGetValue(&hadc2, ADC_DCDC_INJECTED_VOLTAGE_RANK);
		adcDcdcInjectedCurrentInA = (float)injectedCurrentRaw * ADC_CURRENT_SCALE_A;
		adcDcdcInjectedVoltageOutV = (float)injectedVoltageRaw * ADC_VOLTAGE_SCALE_V;
		adcDcdcInjectedValid = true;
		adcDcdcInjectedSampleCount++;

		/* 读取完成后立即启动下一帧，保持每个 DCDC 控制周期最多更新一次注入采样。 */
		if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK)
		{
			adcDcdcInjectedMissCount++;
			adcDcdcInjectedStarted = false;
		}
	}
	else
	{
		/* 正常情况下 100us 足够完成两路56 cycles采样；若未完成，说明 ADC 负载或状态需要继续观察。 */
		adcDcdcInjectedMissCount++;
	}
}

/**
 * @brief 获取 DCDC 控制专用 ADC 注入采样快照。
 * @param currentInA 输出参数，返回输入电流注入采样值，单位 A；允许为 NULL。
 * @param voltageOutV 输出参数，返回输出电压注入采样值，单位 V；允许为 NULL。
 * @param sampleCount 输出参数，返回注入采样成功更新次数；允许为 NULL。
 * @param missCount 输出参数，返回注入采样未完成或启动失败次数；允许为 NULL。
 * @retval true 表示已经获得过有效注入采样；false 表示尚无有效数据。
 * @note 该接口只提供日志快照，不改变 DCDC 控制和保护逻辑。
 */
bool ADC_Get_DCDC_InjectedSnapshot(float *currentInA,
								   float *voltageOutV,
								   uint32_t *sampleCount,
								   uint32_t *missCount)
{
	if (currentInA != NULL)
	{
		*currentInA = adcDcdcInjectedCurrentInA;
	}

	if (voltageOutV != NULL)
	{
		*voltageOutV = adcDcdcInjectedVoltageOutV;
	}

	if (sampleCount != NULL)
	{
		*sampleCount = adcDcdcInjectedSampleCount;
	}

	if (missCount != NULL)
	{
		*missCount = adcDcdcInjectedMissCount;
	}

	return adcDcdcInjectedValid;
}

/**
 * @brief 清零 DCDC ADC2/ADC3 输入电流对比统计窗口。
 * @param 无。
 * @retval 无。
 * @note 启动 ADC3 定相采样或读取完 500ms 窗口后调用，避免不同测试阶段的数据混在一起。
 */
static void ADC_Reset_DCDC_PwmSyncCompareStats(void)
{
	adcDcdcPwmSyncCompareStats.valid = false;
	adcDcdcPwmSyncCompareStats.sample_count = 0U;
	adcDcdcPwmSyncCompareStats.adc2_min_a = 0.0f;
	adcDcdcPwmSyncCompareStats.adc2_max_a = 0.0f;
	adcDcdcPwmSyncCompareStats.adc2_step_max_a = 0.0f;
	adcDcdcPwmSyncCompareStats.adc3_min_a = 0.0f;
	adcDcdcPwmSyncCompareStats.adc3_max_a = 0.0f;
	adcDcdcPwmSyncCompareStats.adc3_step_max_a = 0.0f;
	adcDcdcPwmSyncCompareStats.diff_abs_max_a = 0.0f;
	adcDcdcPwmSyncLastAdc2CurrentInA = 0.0f;
	adcDcdcPwmSyncLastAdc3CurrentInA = 0.0f;
	adcDcdcPwmSyncCompareLastReady = false;
}

/**
 * @brief 更新 DCDC ADC2/ADC3 输入电流对比统计窗口。
 * @param adc2CurrentInA ADC2 DMA 当前输入电流，单位 A。
 * @param adc3CurrentInA ADC3 PWM 定相当前输入电流，单位 A。
 * @retval 无。
 * @note 由 10kHz DCDC 中断路径调用，只做简单 min/max/跳变统计，不打印日志、不改变控制输入。
 */
static void ADC_Update_DCDC_PwmSyncCompareStats(float adc2CurrentInA, float adc3CurrentInA)
{
	float adc2StepA = 0.0f;
	float adc3StepA = 0.0f;
	float diffAbsA = fabsf(adc3CurrentInA - adc2CurrentInA);

	if (adcDcdcPwmSyncCompareStats.valid == false)
	{
		/* 本窗口首个有效样本只初始化范围，不计算跳变，避免把启动默认值算成噪声。 */
		adcDcdcPwmSyncCompareStats.valid = true;
		adcDcdcPwmSyncCompareStats.sample_count = 1U;
		adcDcdcPwmSyncCompareStats.adc2_min_a = adc2CurrentInA;
		adcDcdcPwmSyncCompareStats.adc2_max_a = adc2CurrentInA;
		adcDcdcPwmSyncCompareStats.adc3_min_a = adc3CurrentInA;
		adcDcdcPwmSyncCompareStats.adc3_max_a = adc3CurrentInA;
		adcDcdcPwmSyncCompareStats.diff_abs_max_a = diffAbsA;
	}
	else
	{
		adcDcdcPwmSyncCompareStats.sample_count++;

		if (adc2CurrentInA < adcDcdcPwmSyncCompareStats.adc2_min_a)
		{
			adcDcdcPwmSyncCompareStats.adc2_min_a = adc2CurrentInA;
		}
		if (adc2CurrentInA > adcDcdcPwmSyncCompareStats.adc2_max_a)
		{
			adcDcdcPwmSyncCompareStats.adc2_max_a = adc2CurrentInA;
		}
		if (adc3CurrentInA < adcDcdcPwmSyncCompareStats.adc3_min_a)
		{
			adcDcdcPwmSyncCompareStats.adc3_min_a = adc3CurrentInA;
		}
		if (adc3CurrentInA > adcDcdcPwmSyncCompareStats.adc3_max_a)
		{
			adcDcdcPwmSyncCompareStats.adc3_max_a = adc3CurrentInA;
		}
		if (diffAbsA > adcDcdcPwmSyncCompareStats.diff_abs_max_a)
		{
			adcDcdcPwmSyncCompareStats.diff_abs_max_a = diffAbsA;
		}
	}

	if (adcDcdcPwmSyncCompareLastReady != false)
	{
		/* 相邻样本最大跳变用于判断采样点是否踩到 PWM 开关噪声，比单点瞬时值更适合看抖动。 */
		adc2StepA = fabsf(adc2CurrentInA - adcDcdcPwmSyncLastAdc2CurrentInA);
		adc3StepA = fabsf(adc3CurrentInA - adcDcdcPwmSyncLastAdc3CurrentInA);
		if (adc2StepA > adcDcdcPwmSyncCompareStats.adc2_step_max_a)
		{
			adcDcdcPwmSyncCompareStats.adc2_step_max_a = adc2StepA;
		}
		if (adc3StepA > adcDcdcPwmSyncCompareStats.adc3_step_max_a)
		{
			adcDcdcPwmSyncCompareStats.adc3_step_max_a = adc3StepA;
		}
	}

	adcDcdcPwmSyncLastAdc2CurrentInA = adc2CurrentInA;
	adcDcdcPwmSyncLastAdc3CurrentInA = adc3CurrentInA;
	adcDcdcPwmSyncCompareLastReady = true;
}

/**
 * @brief 清零 DCDC ADC3 PWM 定相8点平均缓冲。
 * @param 无。
 * @retval 无。
 * @note 启动和停机边界调用，避免上一轮运行的ADC3样本残留到下一次DCDC启动控制里。
 */
static void ADC_Reset_DCDC_PwmSyncAverage(void)
{
	uint8_t index = 0U;

	for (index = 0U; index < ADC_DCDC_PWM_SYNC_DMA_LENGTH; index++)
	{
		/* DMA缓冲逐项清零，保证重新启动前8点平均值不会混入旧PWM周期样本。 */
		adcDcdcPwmSyncRawValues[index] = 0U;
	}

	adcDcdcPwmSyncRawValue = 0U;
	adcDcdcPwmSyncAverageRawValue = 0U;
	adcDcdcPwmSyncCurrentInA = 0.0f;
	adcDcdcPwmSyncAverageInA = 0.0f;
	adcDcdcPwmSyncAverageValid = false;
}

/**
 * @brief 从 ADC3 DMA 8点缓冲计算 DCDC 控制用输入电流平均值。
 * @param 无。
 * @retval true 表示8个PWM周期样本均有效，平均值可交给DCDC控制环；false 表示样本不足。
 * @note 由10kHz DCDC控制中断路径调用；只做8点求和，不等待ADC转换，避免阻塞闭环。
 */
static bool ADC_Update_DCDC_PwmSyncAverage(void)
{
	uint8_t index = 0U;
	uint8_t validCount = 0U;
	uint32_t rawSum = 0U;
	uint32_t dmaRemainCount = DMA2_Stream1->NDTR;
	uint32_t dmaNextIndex = 0U;
	uint32_t dmaLatestIndex = 0U;

	for (index = 0U; index < ADC_DCDC_PWM_SYNC_DMA_LENGTH; index++)
	{
		uint16_t rawValue = adcDcdcPwmSyncRawValues[index];

		if (rawValue != 0U)
		{
			/* 只统计非0样本；启动前几拍DMA缓冲可能还没填满，不能提前给控制环使用。 */
			rawSum += (uint32_t)rawValue;
			validCount++;
		}
	}

	if (validCount < ADC_DCDC_PWM_SYNC_AVG_VALID_COUNT)
	{
		adcDcdcPwmSyncAverageValid = false;
		return false;
	}

	if (dmaRemainCount <= ADC_DCDC_PWM_SYNC_DMA_LENGTH)
	{
		/* NDTR表示DMA还剩几个位置要写；换算出最近完成写入的位置，供诊断快照观察最新原始值。 */
		dmaNextIndex = ADC_DCDC_PWM_SYNC_DMA_LENGTH - dmaRemainCount;
		if (dmaNextIndex >= ADC_DCDC_PWM_SYNC_DMA_LENGTH)
		{
			dmaNextIndex = 0U;
		}

		dmaLatestIndex = (dmaNextIndex == 0U)
							 ? (ADC_DCDC_PWM_SYNC_DMA_LENGTH - 1U)
							 : (dmaNextIndex - 1U);
		adcDcdcPwmSyncRawValue = adcDcdcPwmSyncRawValues[dmaLatestIndex];
	}
	else
	{
		/* DMA状态异常时仍保留平均值计算结果，但最新原始值置0，便于诊断发现NDTR不合理。 */
		adcDcdcPwmSyncRawValue = 0U;
	}

	adcDcdcPwmSyncCurrentInA = (float)adcDcdcPwmSyncRawValue * ADC_CURRENT_SCALE_A;
	adcDcdcPwmSyncAverageRawValue = (uint16_t)(rawSum / (uint32_t)validCount);
	adcDcdcPwmSyncAverageInA = (((float)rawSum / (float)validCount) * ADC_CURRENT_SCALE_A);
	adcDcdcPwmSyncAverageValid = true;

	return true;
}

/**
 * @brief 启动 DCDC ADC3 PWM 定相输入电流采样。
 * @param 无。
 * @retval 无。
 * @note 由 DCDC_Start() 在 TIM3 PWM 启动后调用；先启动 ADC3 DMA，再打开 TIM3_CH4 内部触发脉冲，避免 100kHz 采样结果被软件漏读。
 */
void ADC_DCDC_PwmSyncStart(void)
{
	if (ADC_DCDC_PWM_SYNC_SAMPLE_ENABLE == 0U)
	{
		/* 诊断总开关关闭时保持原采样链路，不启动 ADC3 和 TIM3_CH4。 */
		return;
	}

	adcDcdcPwmSyncValid = false;
	adcDcdcPwmSyncStarted = false;
	adcDcdcPwmSyncSampleCount = 0U;
	adcDcdcPwmSyncMissCount = 0U;
	ADC_Reset_DCDC_PwmSyncAverage();
	ADC_Reset_DCDC_PwmSyncCompareStats();

	/* 清除旧普通转换标志，避免上一次停机前的 EOC/OVR 被误读成本次启动状态。 */
	__HAL_ADC_CLEAR_FLAG(&hadc3, ADC_FLAG_EOC | ADC_FLAG_OVR);

	if (HAL_ADC_Start_DMA(&hadc3, (uint32_t *)adcDcdcPwmSyncRawValues, ADC_DCDC_PWM_SYNC_DMA_LENGTH) != HAL_OK)
	{
		adcDcdcPwmSyncMissCount++;
		return;
	}

	adcDcdcPwmSyncStarted = true;

	/* TIM3_CH4 只生成内部 OC4REF/TRGO，不输出到 GPIO；启动失败只影响诊断，不影响原 DCDC 控制。 */
	if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4) != HAL_OK)
	{
		adcDcdcPwmSyncStarted = false;
		adcDcdcPwmSyncMissCount++;
		(void)HAL_ADC_Stop_DMA(&hadc3);
	}
}

/**
 * @brief 停止 DCDC ADC3 PWM 定相输入电流采样。
 * @param 无。
 * @retval 无。
 * @note 由 PWM_Disable() 调用；先关闭 TIM3_CH4 触发，再停止 ADC3 DMA，避免停机后继续采样旧 PWM 相位。
 */
void ADC_DCDC_PwmSyncStop(void)
{
	if ((ADC_DCDC_PWM_SYNC_SAMPLE_ENABLE == 0U) || (adcDcdcPwmSyncStarted == false))
	{
		/* IDLE 中断会反复调用 PWM_Disable()；未启动时直接返回，避免在待机里重复访问 HAL 外设。 */
		return;
	}

	(void)HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_4);
	(void)HAL_ADC_Stop_DMA(&hadc3);
	adcDcdcPwmSyncStarted = false;
	adcDcdcPwmSyncValid = false;
	ADC_Reset_DCDC_PwmSyncAverage();
}

/**
 * @brief 读取 DCDC ADC3 PWM 定相输入电流采样。
 * @param 无。
 * @retval 无。
 * @note 由 DCDC 10kHz 控制中断调用；只读取 DMA 中最新的 ADC3 定相结果，不等待转换完成，避免阻塞闭环。
 */
void ADC_Process_DCDC_PwmSyncData(void)
{
	if ((ADC_DCDC_PWM_SYNC_SAMPLE_ENABLE == 0U) || (adcDcdcPwmSyncStarted == false))
	{
		return;
	}

	if (ADC_Update_DCDC_PwmSyncAverage() == true)
	{
		/* DMA持续保存最近8个PWM定相样本；控制中断只读取短窗口平均值，不等待ADC转换完成。 */
		adcDcdcPwmSyncValid = true;
		adcDcdcPwmSyncSampleCount++;
		ADC_Update_DCDC_PwmSyncCompareStats(DCDC_Current_IN, adcDcdcPwmSyncAverageInA);
	}
	else
	{
		/* 启动最初8个PWM周期内平均值不可用；若长期不可用，说明 TIM3_TRGO/ADC3/DMA 链路仍未打通。 */
		adcDcdcPwmSyncMissCount++;
	}
}

/**
 * @brief 获取 DCDC ADC3 PWM 定相输入电流采样快照。
 * @param currentInA 输出参数，返回 ADC3 定相输入电流采样值，单位 A；允许为 NULL。
 * @param sampleCount 输出参数，返回 ADC3 定相采样成功更新次数；允许为 NULL。
 * @param missCount 输出参数，返回 ADC3 定相采样未就绪次数；允许为 NULL。
 * @retval true 表示已经获得过有效 ADC3 定相采样；false 表示尚无有效数据。
 * @note 该接口只提供日志快照，不改变 DCDC 控制和保护逻辑。
 */
bool ADC_Get_DCDC_PwmSyncSnapshot(float *currentInA,
								  uint32_t *sampleCount,
								  uint32_t *missCount)
{
	if (currentInA != NULL)
	{
		*currentInA = adcDcdcPwmSyncCurrentInA;
	}

	if (sampleCount != NULL)
	{
		*sampleCount = adcDcdcPwmSyncSampleCount;
	}

	if (missCount != NULL)
	{
		*missCount = adcDcdcPwmSyncMissCount;
	}

	return adcDcdcPwmSyncValid;
}

/**
 * @brief 获取 DCDC ADC3 PWM 定相8点平均输入电流。
 * @param currentInA 输出参数，返回最近8个PWM周期的输入电流平均值，单位 A；允许为 NULL。
 * @param sampleCount 输出参数，返回10kHz控制中断成功更新平均值次数；允许为 NULL。
 * @param missCount 输出参数，返回平均值未就绪次数；允许为 NULL。
 * @retval true 表示8点平均值当前有效；false 表示ADC3未启动或缓冲未填满。
 * @note DCDC控制环可使用该平均值降低电流采样噪声；硬过流保护仍必须使用ADC2原始电流。
 */
bool ADC_Get_DCDC_PwmSyncAverage(float *currentInA,
								 uint32_t *sampleCount,
								 uint32_t *missCount)
{
	if (currentInA != NULL)
	{
		*currentInA = adcDcdcPwmSyncAverageInA;
	}

	if (sampleCount != NULL)
	{
		*sampleCount = adcDcdcPwmSyncSampleCount;
	}

	if (missCount != NULL)
	{
		*missCount = adcDcdcPwmSyncMissCount;
	}

	return adcDcdcPwmSyncAverageValid;
}

/**
 * @brief 获取 DCDC 输入电流 ADC 原始计数快照。
 * @param adc2CurrentRaw 输出参数，返回 ADC2 普通 DMA 输入电流原始计数；允许为 NULL。
 * @param adc3LatestRaw 输出参数，返回 ADC3 PWM 定相最近一次输入电流原始计数；允许为 NULL。
 * @param adc3AverageRaw 输出参数，返回 ADC3 PWM 定相8点平均输入电流原始计数；允许为 NULL。
 * @retval true 表示 ADC3 8点平均原始计数当前有效；false 表示 ADC3 未启动或8点缓冲尚未填满。
 * @note 该接口只用于0A/5A/10A电流校准日志，不改变 ADC、DCDC 控制或保护逻辑。
 */
bool ADC_Get_DCDC_InputCurrentRawCounts(uint16_t *adc2CurrentRaw,
										uint16_t *adc3LatestRaw,
										uint16_t *adc3AverageRaw)
{
	if (adc2CurrentRaw != NULL)
	{
		/* ADC2 原始计数来自现有四路 DMA，作为硬保护和原控制链的原始来源。 */
		*adc2CurrentRaw = adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_STACK_CURRENT)];
	}

	if (adc3LatestRaw != NULL)
	{
		/* ADC3 最近计数用于确认定相采样仍在刷新，不做滤波或换算。 */
		*adc3LatestRaw = adcDcdcPwmSyncRawValue;
	}

	if (adc3AverageRaw != NULL)
	{
		/* ADC3 平均计数用于后续按原始 ADC count 拟合零点偏移和比例系数。 */
		*adc3AverageRaw = adcDcdcPwmSyncAverageRawValue;
	}

	return adcDcdcPwmSyncAverageValid;
}

/**
 * @brief 获取 DCDC ADC3 PWM 定相采样寄存器诊断信息。
 * @param rawValue 输出参数，返回 ADC3 DMA 最近一次原始值；允许为 NULL。
 * @param adcStatusReg 输出参数，返回 ADC3->SR 状态寄存器；允许为 NULL。
 * @param adcControlReg2 输出参数，返回 ADC3->CR2 控制寄存器；允许为 NULL。
 * @param dmaRemainCount 输出参数，返回 DMA2_Stream1->NDTR 剩余计数；允许为 NULL。
 * @param timControlReg2 输出参数，返回 TIM3->CR2，确认 TRGO 是否配置为 OC4REF；允许为 NULL。
 * @param timCaptureEnableReg 输出参数，返回 TIM3->CCER，确认 CH4 触发通道是否已打开；允许为 NULL。
 * @retval 无。
 * @note 该接口只用于 SWO 低频诊断，不改变 ADC、DMA、TIM 或 DCDC 控制状态。
 */
/**
 * @brief 读取并清零 DCDC ADC2/ADC3 输入电流对比统计窗口。
 * @param stats 输出参数，返回本窗口 ADC2/ADC3 的 min/max/最大跳变等统计结果；不允许为 NULL。
 * @retval true 表示本窗口有有效 ADC3 样本，false 表示本窗口没有可比较数据或参数无效。
 * @note 由低频 SWO 任务调用；读取后立即清零窗口，保证每条日志只代表最近一个统计周期。
 */
bool ADC_GetAndReset_DCDC_PwmSyncCompareStats(ADC_DCDC_PwmSyncCompareStats_t *stats)
{
	bool valid = false;

	if (stats == NULL)
	{
		return false;
	}

	*stats = adcDcdcPwmSyncCompareStats;
	valid = adcDcdcPwmSyncCompareStats.valid;

	/* 输出后清零窗口，下一次 500ms 日志重新统计，避免旧数据影响新工况判断。 */
	ADC_Reset_DCDC_PwmSyncCompareStats();

	return valid;
}

void ADC_Get_DCDC_PwmSyncDiagnostics(uint16_t *rawValue,
									 uint32_t *adcStatusReg,
									 uint32_t *adcControlReg2,
									 uint32_t *dmaRemainCount,
									 uint32_t *timControlReg2,
									 uint32_t *timCaptureEnableReg)
{
	if (rawValue != NULL)
	{
		*rawValue = adcDcdcPwmSyncRawValue;
	}

	if (adcStatusReg != NULL)
	{
		*adcStatusReg = hadc3.Instance->SR;
	}

	if (adcControlReg2 != NULL)
	{
		*adcControlReg2 = hadc3.Instance->CR2;
	}

	if (dmaRemainCount != NULL)
	{
		*dmaRemainCount = DMA2_Stream1->NDTR;
	}

	if (timControlReg2 != NULL)
	{
		*timControlReg2 = htim3.Instance->CR2;
	}

	if (timCaptureEnableReg != NULL)
	{
		*timCaptureEnableReg = htim3.Instance->CCER;
	}
}

/**
 * @brief 处理 DCDC 普通 DMA 快速采样数据。
 * @param 无。
 * @retval 无。
 * @note 该函数保留原有四路 DMA 数据路径，供 UI、保护和当前 DCDC 控制逻辑继续使用。
 */
void ADC_Process_DCDC_FastData(void)
{
	float stackVoltageRawV = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_STACK_VOLTAGE)] * ADC_VOLTAGE_SCALE_V;

	DCDC_Current_IN = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_STACK_CURRENT)] * ADC_CURRENT_SCALE_A;
	DCDC_Current_OUT = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_BATTERY_CURRENT)] * ADC_CURRENT_SCALE_A;
	DCDC_Voltage_IN = stackVoltageRawV;
	DCDC_Voltage_OUT = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_BATTERY_VOLTAGE)] * ADC_VOLTAGE_SCALE_V;
	/* 外部保护使用8点中值电压削掉毛刺，DCDC 控制仍继续使用上面的原始换算值。 */
	ADC_UpdateStackVoltProtV(stackVoltageRawV);
}

/**
 * @brief 获取 ACC 点火输入 ADC 原始码。
 * @param 无。
 * @return PA3/ADC1_IN3 最近一次 DMA 原始采样值，范围 0~4095。
 * @note 当前 ACC 使用 PA3/ADC1_IN3，只读 DMA 缓存，不改变 ADC 配置。
 */
uint16_t ADC_GetAccRaw(void)
{
	return adc1DmaRawValues[ADC_ACC_INPUT_INDEX];
}

/**
 * @brief 获取 ACC 点火输入消抖后的开关状态。
 * @param cycle 连续满足门限的调用次数；例如 100ms 调用一次且传 3U，约 300ms 后确认状态。
 * @return true 表示 ACC 点火输入稳定为打开，false 表示 ACC 点火输入稳定为关闭。
 * @note 本函数只做计数消抖，不读取 HAL tick；调用周期由上层任务决定，便于以后放入慢任务统一调度。
 */
bool ADC_IsAccOn(uint16_t cycle)
{
	uint16_t needCycle = cycle;
	uint16_t accRaw = ADC_GetAccRaw();
	bool sampleOn = false;

	if (needCycle == 0U)
	{
		/* cycle 为 0 时按 1 次处理，避免调用方传错参数后状态永远不更新。 */
		needCycle = ADC_ACC_DEFAULT_CYCLE;
	}

	if (accStableOn != false)
	{
		/* 已经确认打开后，只有低于关闭门限才开始关闭消抖，防止边界抖动导致误关。 */
		sampleOn = (accRaw >= ADC_ACC_OFF_RAW_MAX);
	}
	else
	{
		/* 未确认打开时，必须高于打开门限才开始打开消抖。 */
		sampleOn = (accRaw >= ADC_ACC_ON_RAW_MIN);
	}

	if (sampleOn != false)
	{
		accOffCnt = 0U;
		if (accOnCnt < needCycle)
		{
			accOnCnt++;
		}
		if (accOnCnt >= needCycle)
		{
			accStableOn = true;
		}
	}
	else
	{
		accOnCnt = 0U;
		if (accOffCnt < needCycle)
		{
			accOffCnt++;
		}
		if (accOffCnt >= needCycle)
		{
			accStableOn = false;
		}
	}

	return accStableOn;
}

void ADC_Process_SystemSlowData(void)
{
	static bool filter_ready = false;
	float rntc_stack = 0.0f;
	float stack_temp_raw = (float)adc1DmaRawValues[ADC_STACK_TEMP];
	float in_h2_pressure_raw = (float)adc1DmaRawValues[ADC_H2_INLET_PRESSURE];

	ADC_Process_DCDC_FastData();
	adcAllValues[ADC_STACK_TEMP] = stack_temp_raw;
	adcAllValues[ADC_H2_INLET_PRESSURE] = in_h2_pressure_raw;
	inH2PressureVolt = (in_h2_pressure_raw * ADC_RAW_REF_V) / ADC_RAW_FULL_SCALE;

	if (stack_temp_raw > ADC_NTC_RAW_MIN)
	{
		rntc_stack = (ADC_NTC_PULLUP_KOHM_FACTOR / stack_temp_raw) - ADC_NTC_SERIES_KOHM;
		if (rntc_stack > 0.0f)
		{
			adcPhysicalValues[ADC_STACK_TEMP] =
				(1.0f / ((1.0f / ADC_NTC_T0_K) +
						 (1.0f / ADC_NTC_B_VALUE) * logf((rntc_stack * 1000.0f) / ADC_NTC_R0_OHM))) -
				273.15f;
		}
		else
		{
			adcPhysicalValues[ADC_STACK_TEMP] = ADC_SENSOR_INVALID_TEMP_C;
		}
	}
	else
	{
		adcPhysicalValues[ADC_STACK_TEMP] = ADC_SENSOR_INVALID_TEMP_C;
	}

	adcPhysicalValues[ADC_H2_INLET_PRESSURE] =
		ADC_PRESSURE_SCALE_KPA * in_h2_pressure_raw + ADC_PRESSURE_OFFSET_KPA;

	if (filter_ready == false)
	{
		adcPhysicalFilteredValues[ADC_STACK_TEMP] = adcPhysicalValues[ADC_STACK_TEMP];
		adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE] = adcPhysicalValues[ADC_H2_INLET_PRESSURE];
		filter_ready = true;
	}
	else
	{
		adcPhysicalFilteredValues[ADC_STACK_TEMP] =
			ADC_SYSTEM_SLOW_ALPHA * adcPhysicalValues[ADC_STACK_TEMP] +
			(1.0f - ADC_SYSTEM_SLOW_ALPHA) * adcPhysicalFilteredValues[ADC_STACK_TEMP];
		adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE] =
			ADC_SYSTEM_SLOW_ALPHA * adcPhysicalValues[ADC_H2_INLET_PRESSURE] +
			(1.0f - ADC_SYSTEM_SLOW_ALPHA) * adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE];
	}

	/* ADC 转温度本身保留 float，小数温度给温控使用，旧整数温度继续给保护和兼容 UI 使用。 */
	PileTempC = adcPhysicalFilteredValues[ADC_STACK_TEMP];
	Pile_Temperature = (int16_t)PileTempC;
	inH2Pressure = adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE];
}

/**
 * @brief  adc值处理总入口
 */
void ADC_Process_ALLData(void)
{
	ADC_AllADC_RawData();
	ADC_Calculate_Voltage();
	ADC_Calculate_Current();
	ADC_Calculate_NTCTemp();
	ADC_Calculate_Pressure();
	ADC_Apply_Filter();

	// 赋值到全局
	DCDC_Current_IN = adcPhysicalValues[ADC_STACK_CURRENT];
	DCDC_Current_OUT = adcPhysicalValues[ADC_BATTERY_CURRENT];
	DCDC_Voltage_IN = adcPhysicalValues[ADC_STACK_VOLTAGE];
	DCDC_Voltage_OUT = adcPhysicalValues[ADC_BATTERY_VOLTAGE];
	/* 旧全量入口如果被恢复调用，也要同步维护外部保护专用中值电压。 */
	ADC_UpdateStackVoltProtV(DCDC_Voltage_IN);
	/* 全量旧入口也同步维护小数温度缓存，避免不同 ADC 路径下温控读到旧值。 */
	PileTempC = adcPhysicalFilteredValues[ADC_STACK_TEMP];
	Pile_Temperature = (int16_t)PileTempC;
	inH2Pressure = adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE];
	inH2PressureVolt = (adcAllValues[ADC_H2_INLET_PRESSURE] * ADC_RAW_REF_V) / ADC_RAW_FULL_SCALE;
}

/**********************************************************获取电堆电瓶电压电流值-DMA-end-***********************************************************/
