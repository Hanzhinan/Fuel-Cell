/**
 ******************************************************************************
 * @file    ADC_Driver.h
 * @author  Your Name
 * @version V1.0.0
 * @date    DD-MMM-YYYY
 * @brief   ADC采样驱动接口头文件，提供ADC1/ADC2普通DMA采样、DCDC ADC3定相采样和电气量换算接口。
 *
 * @note    ADC_Processor_Init()在系统初始化阶段调用；DCDC_Control_ISR()周期调用快速采样处理和ADC3定相采样处理；
 *          DCDC_DebugLogTask_100ms()通过本文件的只读接口输出低频诊断日志。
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
    ADC_H2_INLET_PRESSURE = 2, // 进氢压力ADC原始值
    ADC_ACC_INPUT = 3,         // ACC点火输入ADC原始值，硬件使用PA3/ADC1_IN3
    ADC_STACK_CURRENT = 4,      // 电堆电流ADC原始值
    ADC_BATTERY_CURRENT = 5,    // 电瓶电流ADC原始值
    ADC_STACK_VOLTAGE = 6,      // 电堆电压ADC原始值
    ADC_BATTERY_VOLTAGE = 7,    // 电瓶电压ADC原始值
  } ADC_Channel_Index_t;

  /**
   * @brief DCDC 输入电流 ADC2/ADC3 对比统计结构体。
   * @note 该结构体只用于 500ms SWO 诊断窗口，统计原 ADC2 DMA 输入电流和 ADC3 PWM 定相输入电流的抖动范围，不参与控制和保护。
   */
  typedef struct
  {
    bool valid;             /* true 表示本统计窗口内至少有 1 个有效 ADC3 样本，false 表示本窗口没有可比较数据。 */
    uint32_t sample_count;  /* 本统计窗口内参与 ADC2/ADC3 对比的有效样本数量。 */
    float adc2_min_a;       /* 本统计窗口内 ADC2 DMA 输入电流最小值，单位 A。 */
    float adc2_max_a;       /* 本统计窗口内 ADC2 DMA 输入电流最大值，单位 A。 */
    float adc2_step_max_a;  /* 本统计窗口内 ADC2 DMA 输入电流相邻样本最大跳变量，单位 A。 */
    float adc3_min_a;       /* 本统计窗口内 ADC3 PWM 定相输入电流最小值，单位 A。 */
    float adc3_max_a;       /* 本统计窗口内 ADC3 PWM 定相输入电流最大值，单位 A。 */
    float adc3_step_max_a;  /* 本统计窗口内 ADC3 PWM 定相输入电流相邻样本最大跳变量，单位 A。 */
    float diff_abs_max_a;   /* 本统计窗口内 ADC2 与 ADC3 输入电流绝对差值最大值，单位 A。 */
  } ADC_DCDC_PwmSyncCompareStats_t;

  extern float stackVoltProtV; /* 电堆输入电压保护专用值，单位 V；由 ADC 快速路径按最近8点中值更新，只供外部保护使用。 */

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

  /**
   * @brief 处理 DCDC 控制专用 ADC 注入采样。
   * @param 无。
   * @retval 无。
   * @note 由 DCDC 10kHz 控制中断调用；函数只读取上一帧注入结果并启动下一帧，不阻塞等待转换完成。
   */
  void ADC_Process_DCDC_InjectedData(void);

  /**
   * @brief 获取 DCDC 控制专用 ADC 注入采样快照。
   * @param currentInA 输出参数，返回输入电流注入采样值，单位 A；允许传入 NULL。
   * @param voltageOutV 输出参数，返回输出电压注入采样值，单位 V；允许传入 NULL。
   * @param sampleCount 输出参数，返回成功更新次数；允许传入 NULL。
   * @param missCount 输出参数，返回未及时完成或启动失败次数；允许传入 NULL。
   * @retval true 表示已经至少获得过一次有效注入采样；false 表示当前还没有有效数据。
   * @note 该接口只用于日志和验证，当前不直接改变 DCDC 控制或保护输入。
   */
  bool ADC_Get_DCDC_InjectedSnapshot(float *currentInA,
                                     float *voltageOutV,
                                     uint32_t *sampleCount,
                                     uint32_t *missCount);

  /**
   * @brief 启动 DCDC ADC3 PWM 定相输入电流采样。
   * @param 无。
   * @retval 无。
   * @note 由 DCDC_Start() 在 TIM3 PWM 启动后调用；该采样只做诊断对比，不改变控制或保护输入。
   */
  void ADC_DCDC_PwmSyncStart(void);

  /**
   * @brief 停止 DCDC ADC3 PWM 定相输入电流采样。
   * @param 无。
   * @retval 无。
   * @note 由 PWM_Disable() 调用，保证停机后 TIM3_CH4 不再通过 TIM3_TRGO 触发 ADC3 DMA 采样。
   */
  void ADC_DCDC_PwmSyncStop(void);

  /**
   * @brief 处理 DCDC ADC3 PWM 定相输入电流采样数据。
   * @param 无。
   * @retval 无。
   * @note 由 DCDC 10kHz 控制中断调用，只读取 ADC3 DMA 最新快照，不阻塞等待 ADC 转换。
   */
  void ADC_Process_DCDC_PwmSyncData(void);

  /**
   * @brief 获取 DCDC ADC3 PWM 定相输入电流采样快照。
   * @param currentInA 输出参数，返回 ADC3 定相输入电流采样值，单位 A；允许传入 NULL。
   * @param sampleCount 输出参数，返回 ADC3 定相采样成功次数；允许传入 NULL。
   * @param missCount 输出参数，返回 ADC3 定相采样未就绪次数；允许传入 NULL。
   * @retval true 表示已经至少获得过一次有效 ADC3 定相采样；false 表示当前还没有有效数据。
   * @note 该接口只用于 SWO 日志和降噪验证，当前不直接改变 DCDC 控制或保护输入。
   */
  bool ADC_Get_DCDC_PwmSyncSnapshot(float *currentInA,
                                    uint32_t *sampleCount,
                                    uint32_t *missCount);

  /**
   * @brief 获取 DCDC ADC3 PWM 定相8点平均输入电流。
   * @param currentInA 输出参数，返回最近8个PWM周期的输入电流平均值，单位 A；允许传入 NULL。
   * @param sampleCount 输出参数，返回10kHz控制中断成功更新平均值次数；允许传入 NULL。
   * @param missCount 输出参数，返回平均值未就绪次数；允许传入 NULL。
   * @retval true 表示8点平均值当前有效；false 表示ADC3未启动或缓冲未填满。
   * @note DCDC控制环可使用该平均值降低电流采样噪声；硬过流保护仍必须使用ADC2原始电流。
   */
  bool ADC_Get_DCDC_PwmSyncAverage(float *currentInA,
                                   uint32_t *sampleCount,
                                   uint32_t *missCount);

  /**
   * @brief 获取 DCDC 输入电流 ADC 原始计数快照。
   * @param adc2CurrentRaw 输出参数，返回 ADC2 普通 DMA 输入电流原始计数；允许传入 NULL。
   * @param adc3LatestRaw 输出参数，返回 ADC3 PWM 定相最近一次输入电流原始计数；允许传入 NULL。
   * @param adc3AverageRaw 输出参数，返回 ADC3 PWM 定相8点平均输入电流原始计数；允许传入 NULL。
   * @retval true 表示 ADC3 8点平均原始计数当前有效；false 表示 ADC3 未启动或8点缓冲尚未填满。
   * @note 该接口只用于0A/5A/10A电流校准日志，不改变 ADC、DCDC 控制或保护逻辑。
   */
  bool ADC_Get_DCDC_InputCurrentRawCounts(uint16_t *adc2CurrentRaw,
                                          uint16_t *adc3LatestRaw,
                                          uint16_t *adc3AverageRaw);

  /**
   * @brief 读取并清零 DCDC ADC2/ADC3 输入电流对比统计窗口。
   * @param stats 输出参数，返回 500ms 窗口内 ADC2/ADC3 输入电流 min/max/最大跳变等统计结果；不允许传入 NULL。
   * @retval true 表示本窗口有有效 ADC3 样本，false 表示本窗口没有可比较数据。
   * @note 由低频 SWO 诊断任务调用；函数会清零窗口统计，下一窗口重新开始，不改变 DCDC 控制和保护输入。
   */
  bool ADC_GetAndReset_DCDC_PwmSyncCompareStats(ADC_DCDC_PwmSyncCompareStats_t *stats);

  /**
   * @brief 获取 DCDC ADC3 PWM 定相采样寄存器诊断信息。
   * @param rawValue 输出参数，返回 ADC3 DMA 最近一次原始值；允许传入 NULL。
   * @param adcStatusReg 输出参数，返回 ADC3->SR 状态寄存器；允许传入 NULL。
   * @param adcControlReg2 输出参数，返回 ADC3->CR2 控制寄存器；允许传入 NULL。
   * @param dmaRemainCount 输出参数，返回 DMA2_Stream1->NDTR 剩余计数；允许传入 NULL。
   * @param timControlReg2 输出参数，返回 TIM3->CR2，确认 TRGO 是否配置为 OC4REF；允许传入 NULL。
   * @param timCaptureEnableReg 输出参数，返回 TIM3->CCER，确认 CH4 触发通道是否已打开；允许传入 NULL。
   * @retval 无。
   * @note 该接口只用于 SWO 低频诊断，不改变 ADC、DMA、TIM 或 DCDC 控制状态。
   */
  void ADC_Get_DCDC_PwmSyncDiagnostics(uint16_t *rawValue,
                                       uint32_t *adcStatusReg,
                                       uint32_t *adcControlReg2,
                                       uint32_t *dmaRemainCount,
                                       uint32_t *timControlReg2,
                                       uint32_t *timCaptureEnableReg);

  /* System slow path: cached voltage/current + stack temperature + inlet H2 pressure. */
  void ADC_Process_SystemSlowData(void);

  /**
   * @brief 获取 ACC 点火输入 ADC 原始码。
   * @param 无。
   * @retval PA3/ADC1_IN3 最近一次 DMA 原始采样值，范围 0~4095。
   * @note 当前 ACC 使用 PA3/ADC1_IN3；该接口只读采样缓存，不改变 ADC 配置。
   */
  uint16_t ADC_GetAccRaw(void);

  /**
   * @brief 获取 ACC 点火输入消抖后的开关状态。
   * @param cycle 连续满足门限的调用次数；例如 100ms 调用一次且传 3U，约 300ms 后确认状态。
   * @retval true 表示 ACC 点火输入稳定为打开。
   * @retval false 表示 ACC 点火输入稳定为关闭。
   * @note 本函数只做计数消抖，不读取 HAL tick；调用周期由上层任务决定。
   */
  bool ADC_IsAccOn(uint16_t cycle);

#ifdef __cplusplus
}
#endif

#endif /* __ADC_DRIVER_H */
