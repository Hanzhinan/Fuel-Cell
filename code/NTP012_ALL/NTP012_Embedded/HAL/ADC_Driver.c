#include "ADC_Driver.h"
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
#define ADC_VOLTAGE_SCALE_V 0.03164f
#define ADC_CURRENT_SCALE_A 0.008059f
#define ADC_ADC2_RAW_INDEX(channel) ((uint8_t)((channel) - ADC1_CHANNEL_COUNT))
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/

/**
 * @brief adc1原始值,包含从上板传感器获取的电压电流4个原始值,0-3
 * values[0-3] : 0:电堆温度ADC原始值， 1:环境温度ADC原始值，2:进氢压力ADC原始值，3:排氢压力ADC原始值
 */
static uint16_t adc1DmaRawValues[ADC1_CHANNEL_COUNT];

/**
 * @brief adc2原始值,包含从底板电瓶电堆获取的电压电流4个原始值,4-7
 * values[0-3] : 4:电堆电压ADC原始值，5:电瓶电压ADC原始值，6:电堆电流ADC原始值，7:电瓶电流ADC原始值
 */
static uint16_t adc2DmaRawValues[ADC2_CHANNEL_COUNT];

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

int16_t Get_SC_Temp(uint8_t Channel)
{
	if (Channel == SC_FCtemp)
		return Pile_Temperature;
	else if (Channel == SC_AMtemp)
		return DC_Temperature;
	else
		return 0;
}

float Get_SC_Voltage(uint8_t Channel)
{
	if (Channel == SC_Press_H2)
	{
		return (adcAllValues[ADC_H2_INLET_PRESSURE] * 5.0f / 4095.0f);
	}
	else
		return 0;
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
	// 排氢压力
	adcPhysicalValues[ADC_H2_OUTLET_PRESSURE] = 0.10072f * adcAllValues[ADC_H2_OUTLET_PRESSURE] + 18.75f;
}

void ADC_Apply_Filter(void)
{
	adcPhysicalFilteredValues[ADC_STACK_TEMP] = ALPHA * adcPhysicalValues[ADC_STACK_TEMP] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_STACK_TEMP];
	adcPhysicalFilteredValues[ADC_ENV_TEMP] = ALPHA * adcPhysicalValues[ADC_ENV_TEMP] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_ENV_TEMP];
	adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE] = ALPHA * adcPhysicalValues[ADC_H2_INLET_PRESSURE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE];
	adcPhysicalFilteredValues[ADC_H2_OUTLET_PRESSURE] = ALPHA * adcPhysicalValues[ADC_H2_OUTLET_PRESSURE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_H2_OUTLET_PRESSURE];
	adcPhysicalFilteredValues[ADC_STACK_VOLTAGE] = ALPHA * adcPhysicalValues[ADC_STACK_VOLTAGE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_STACK_VOLTAGE];	   // 电堆电压
	adcPhysicalFilteredValues[ADC_BATTERY_VOLTAGE] = ALPHA * adcPhysicalValues[ADC_BATTERY_VOLTAGE] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_BATTERY_VOLTAGE]; // 电瓶电压
	adcPhysicalFilteredValues[ADC_STACK_CURRENT] = ALPHA * adcPhysicalValues[ADC_STACK_CURRENT] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_STACK_CURRENT];	   // 电堆电流
	adcPhysicalFilteredValues[ADC_BATTERY_CURRENT] = ALPHA * adcPhysicalValues[ADC_BATTERY_CURRENT] + (1.0f - ALPHA) * adcPhysicalFilteredValues[ADC_BATTERY_CURRENT]; // 电瓶电流
}

void ADC_Process_DCDC_FastData(void)
{
	DCDC_Current_IN = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_STACK_CURRENT)] * ADC_CURRENT_SCALE_A;
	DCDC_Current_OUT = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_BATTERY_CURRENT)] * ADC_CURRENT_SCALE_A;
	DCDC_Voltage_IN = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_STACK_VOLTAGE)] * ADC_VOLTAGE_SCALE_V;
	DCDC_Voltage_OUT = (float)adc2DmaRawValues[ADC_ADC2_RAW_INDEX(ADC_BATTERY_VOLTAGE)] * ADC_VOLTAGE_SCALE_V;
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

	Pile_Temperature = adcPhysicalFilteredValues[ADC_STACK_TEMP];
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
	Pile_Temperature = adcPhysicalFilteredValues[ADC_STACK_TEMP];
	inH2Pressure = adcPhysicalFilteredValues[ADC_H2_INLET_PRESSURE];
}

/**********************************************************获取电堆电瓶电压电流值-DMA-end-***********************************************************/
