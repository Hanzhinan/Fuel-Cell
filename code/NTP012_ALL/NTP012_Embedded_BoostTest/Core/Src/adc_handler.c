/* // adc_processor.h
#ifndef __ADC_PROCESSOR_H__
#define __ADC_PROCESSOR_H__

// 初始化配置
void ADC_Processor_Init(void);

// 原始数据处理
uint32_t ADC_Process_RawData(uint32_t raw_adc);

// NTC电阻计算
float ADC_Calculate_NTC_Resistance(uint32_t adc_value);

// 温度换算
float ADC_Convert_To_Temperature(float resistance);

// 滤波处理
uint32_t ADC_Apply_Filter(uint32_t *buffer, uint32_t size);

*/
