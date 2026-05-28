/**
 * @file dcConfig.h
 * @brief DCDC 相关历史配置聚合头文件。
 *
 * 当前运行工程只保留仍被编译链路需要的外设和配置头文件。
 * 旧测试入口已删除，避免旧 CAN/host 测试代码重新接入主链。
 */

#include "adc.h"
#include "gpio.h"
#include "can.h"
#include "tim.h"
#include "usart.h"
#include "dcdc.h"
#include "dc_peripheral.h"
//#include "lp.h"
#include "Sys_Config.h"
//#include "iap.h"
#include "modbus_slave.h"

//#define DC_Init DC_Init_30AUDI_V1_0
/* 当前 DCDC 控制入口宏，保留历史命名，实际运行逻辑以后续 DCDC_TEST_Driver.c 为准。 */
#define DCDC_Control DCDC_Control_30AUDI_V1_0
