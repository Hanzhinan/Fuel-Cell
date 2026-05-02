#ifndef __DCCONFIG_H
#define __DCCONFIG_H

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
#include "dc_test.h"
#include "modbus_slave.h"

#if defined NT30AUDI_V1_0 || defined NT30AUDI_V2_0 || defined NT30AUDI_V2_1
#define DC_Init DC_Init_30AUDI_V1_0
#define DCDC_Control DCDC_Control_30AUDI_V1_0

#elif defined NT20AUI_V2_1
#define DC_Init DC_Init_20AUI_V2_1
#define DCDC_Control DCDC_Control_20AUI_V2_1

#elif defined NT20AUI_V2_0
#define DC_Init DC_Init_20AUI_V2_0
#define DCDC_Control DCDC_Control_20AUI_V2_0


#endif

#endif


