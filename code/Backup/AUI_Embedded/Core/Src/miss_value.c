#include "miss_value.h"
#include "dcdc.h"

uint8_t RecvUpper[8] = {0};
volatile float DCDC_Current_IN, DCDC_Current_OUT, DCDC_Voltage_IN, DCDC_Voltage_OUT, DCL_Voltage_OUT;
volatile uint8_t DCDC_RUNState, DCDC_Fault_num, DCDC_Fault_level, DC_WorkStatus;
uint16_t ADC_MultiSC_Buff1[7];
uint16_t ADC_MultiSC_Buff2[6];
LIB_param SysDATE;
volatile SYSTEMDATA_t Sys_bronx_data;
uint8_t UpData[UpDataNum];
uint8_t UnitSwitch, SWJ_FLG, error_clear_flg, TEST_flg;
uint8_t FanDuty;
