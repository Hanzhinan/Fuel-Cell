#ifndef __DCCONFIG_H
#define __DCCONFIG_H

/**
 * @file dcConfig.h
 * @brief 旧 dcConfig 目录下的 DCDC 配置聚合头文件。
 *
 * 本文件保留历史型号宏到初始化/控制函数的映射关系。
 * 旧测试入口已删除，避免旧 CAN/host 测试链路重新进入工程。
 */

#include "adc.h"
#include "gpio.h"
#include "can.h"
#include "tim.h"
#include "usart.h"
#include "dcdc.h"
#include "dc_peripheral.h"
#include "lp.h"
#include "Sys_Config.h"
#include "iap.h"
#include "modbus_slave.h"

#if defined NT30AUDI_V1_0 || defined NT30AUDI_V2_0 || defined NT30AUDI_V2_1
/* NT30AUDI 系列历史初始化入口映射。 */
#define DC_Init DC_Init_30AUDI_V1_0
/* NT30AUDI 系列历史控制入口映射。 */
#define DCDC_Control DCDC_Control_30AUDI_V1_0

#elif defined NT20AUI_V2_1
/* NT20AUI V2.1 历史初始化入口映射。 */
#define DC_Init DC_Init_20AUI_V2_1
/* NT20AUI V2.1 历史控制入口映射。 */
#define DCDC_Control DCDC_Control_20AUI_V2_1

#elif defined NT20AUI_V2_0
/* NT20AUI V2.0 历史初始化入口映射。 */
#define DC_Init DC_Init_20AUI_V2_0
/* NT20AUI V2.0 历史控制入口映射。 */
#define DCDC_Control DCDC_Control_20AUI_V2_0


#endif

#endif


