#ifndef __SYS_PROT_H
#define __SYS_PROT_H

#include "stm32f4xx_hal.h"

#define sensor_success_num 3

#define DC_OT_Warning 0x1   // DC过温报警
#define Pile_OC_Warning 0x2 // 电堆过流报警
#define Pile_UV_Warning 0x3 // 电堆欠压报警
#define Pile_OV_Warning 0x4 // 电堆过压报警
#define Pile_OT_Warning 0x5 // 电堆过温报警
#define InH2_OP_Warning 0x6 // 进氢过压报警
#define InH2_UP_Warning 0x7 // 进氢欠压报警
#define H2_UP_Warning 0x8   // 氢瓶欠压报警
#define H2_Leak_Warning 0x9 // 氢气泄漏报警
#define Evn_OT_Warning 0xA  // 环境温度过温报警
#define Load_OV_Warning 0xB // 电池/负载过压报警
#define Load_UV_Warning 0xC // 电池/负载欠压报警
#define Load_OC_Warning 0xD // 电池/负载过流报警

#define DC_OT_Error 0x81                // DC过温保护
#define DC_TempSensor_Error 0x82        // DC温度传感器故障
#define DC_HardOver_Error 0x83          // DC硬件过流故障
#define Pile_OC_Error 0x84              // 电堆过流保护
#define Pile_UV_Error 0x85              // 电堆欠压保护
#define Pile_OV_Error 0x86              // 电堆过压保护
#define Pile_OT_Error 0x87              // 电堆过温保护
#define Pile_UT_Error 0x88              // 电堆低温保护
#define Pile_TempSensor_Error 0x89      // 电堆温度传感器故障
#define Fan_Error 0x8A                  // 风扇故障
#define InH2_OP_Error 0x8B              // 进氢过压保护
#define InH2_UP_Error 0x8C              // 进氢欠压保护
#define H2_UP_Error 0x8D                // 氢瓶欠压保护
#define H2_Leak_Error 0x8E              // 氢气泄漏保护
#define InH2_PressSensor_Error 0x8F     // 进氢压力传感器故障
#define H2_PressSensor_Error 0x90       // 氢瓶压力传感器故障
#define H2_ContentSensor_Error 0x91     // 氢气浓度传感器故障
#define Evn_OT_Error 0x92               // 环境温度过温保护
#define Evn_UT_Error 0x93               // 环境温度低温保护
#define Evn_TempSensor_Error 0x94       // 环境温度传感器故障
#define Li_over_temp 0x95               // 电池过温
#define Li_short_circuit 0x96           // 短路
#define Li_discharge_over_current 0x97  // 放电过流
#define Li_charge_over_current 0x98     // 充电过流
#define Li_total_voltage_under 0x99     // 总电压欠压
#define Li_total_voltage_over 0x9A      // 总电压过压
#define Li_cell_voltage_under 0x9B      // 单节电池欠压
#define Li_cell_voltage_over 0x9C       // 单节电池过压
#define Li_front_end_collect_error 0x9D // 前端采集错误
#define Li_discharge_low_temp 0x9E      // 放电低温
#define Li_charge_low_temp 0x9F         //  充电低温
#define Li_discharge_over_temp 0xA0     //  放电过温

void Pile_Protect(void);
void DCDC_Protect(void);
void Battery_Protect(void);
void EVN_Temp_Protect(void);
ErrorStatus Fan_Sensor_Check(void);
ErrorStatus DC_TempSensor_Check(void);
ErrorStatus Pile_TempSensor_Check(void);
ErrorStatus InH2_PressSensor_Check(void);
ErrorStatus H2_PressSensor_Check(void);
ErrorStatus H2_ContentSensor_Check(void);
ErrorStatus Evn_TempSensor_Check(void);

void Pile_Alarm(void);
void DCDC_Alarm(void);
void EVN_Temp_Alarm(void);

#endif
