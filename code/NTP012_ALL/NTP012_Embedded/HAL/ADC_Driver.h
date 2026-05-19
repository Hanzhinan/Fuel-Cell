/**
 ******************************************************************************
 * @file    ADC_Driver.h
 * @author  Your Name
 * @version V1.0.0
 * @date    DD-MMM-YYYY
 * @brief   ADC driver header file using DMA for data acquisition
 *
 * @note    This driver handles ADC configuration, and data processing
 ******************************************************************************
 */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __ADC_DRIVER_H
#define __ADC_DRIVER_H

#ifdef __cplusplus
extern "C"
{
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "math.h"
#include <stdint.h>
#include <stdbool.h>

#include "adc.h"
#include "tim.h"
#include "sys_config.h"

  /* Private typedef -----------------------------------------------------------*/
  /**
   * @brief ADC通道枚举定义
   */
  typedef enum
  {
    ADC_STACK_TEMP = 0,         // 电堆温度ADC原始值
    ADC_ENV_TEMP = 1,           // 环境温度ADC原始值
    ADC_H2_INLET_PRESSURE = 2,  // 进氢压力ADC原始值
    ADC_H2_OUTLET_PRESSURE = 3, // 排氢压力ADC原始值
    ADC_STACK_CURRENT = 4,      // 电堆电流ADC原始值
    ADC_BATTERY_CURRENT = 5,    // 电瓶电流ADC原始值
    ADC_STACK_VOLTAGE = 6,      // 电堆电压ADC原始值
    ADC_BATTERY_VOLTAGE = 7,    // 电瓶电压ADC原始值
  } ADC_Channel_Index_t;

  // 初始化配置
  void ADC_Processor_Init(void);

  // 预处理所有ADC值
  void ADC_AllADC_RawData(void);

  // NTC温度计算
  void ADC_Calculate_NTCTemp(void);

  // ADC 电压计算
  void ADC_Calculate_Voltage(void);

  // ADC 电流计算
  void ADC_Calculate_Current(void);

  // ADC 压力计算
  void ADC_Calculate_Pressure(void);

  // 滤波处理
  void ADC_Apply_Filter(void);

  // adc值处理总入口
  void ADC_Process_ALLData(void);

  /* DCDC fast path: voltage/current only, no temperature/pressure/filter. */
  void ADC_Process_DCDC_FastData(void);

  /* System slow path: cached voltage/current + stack temperature + inlet H2 pressure. */
  void ADC_Process_SystemSlowData(void);

#ifdef __cplusplus
}
#endif

#endif /* __ADC_DRIVER_H */
