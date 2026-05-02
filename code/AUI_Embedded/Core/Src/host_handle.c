#include "host_handle.h"

#include <string.h>
#include "user.h"
#include "can.h"
#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_ctrl.h"
#include "tim.h"
#include "flash_helper.h"
#include "dcConfig.h"
#include "miss_value.h"

extern uint8_t CAN_RxBuff[8];
extern uint32_t CAN_RecvID;

uint32_t HW_VER = 0x30201000;

static void SystemPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68801;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BAT_realtimeInfo.systemStatus;
    TxData[1] = System_ParaStructure.BugNumber;
    TxData[2] = System_ParaStructure.ENVtemperature + 40;
    TxData[3] = System_ParaStructure.HydrogenContent;
    memcpy(&TxData[4], &System_ParaStructure.SysRuntime, 4);

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void DCDCPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68802;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(DCDC_Voltage_IN * 10));
    TxData[1] = BYTE1((uint16_t)(DCDC_Voltage_IN * 10));
    if (BAT_realtimeInfo.systemStatus != SYSTEM_STANDBY)
    {
        TxData[2] = BYTE0((uint16_t)(DCDC_Current_IN * 10));
        TxData[3] = BYTE1((uint16_t)(DCDC_Current_IN * 10));
    }
    else
    {
        TxData[2] = 0;
        TxData[3] = 0;
    }
    TxData[4] = BYTE0((uint16_t)(DCDC_Voltage_OUT * 10));
    TxData[5] = BYTE1((uint16_t)(DCDC_Voltage_OUT * 10));
    TxData[6] = DC_Temperature + 40;
    TxData[7] = DC_WorkStatus;
	if(IO_TypeStructure.bit.bit10 == 1)
		TxData[7] = 0x18;
	if(DCDC_Fault_num > 0)
		TxData[7] = DCDC_Fault_num;

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void PilePara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68803;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(DCDC_Voltage_IN * 10));
    TxData[1] = BYTE1((uint16_t)(DCDC_Voltage_IN * 10));
    if (BAT_realtimeInfo.systemStatus != SYSTEM_STANDBY)
    {
        TxData[2] = BYTE0((uint16_t)(DCDC_Current_IN * 10));
        TxData[3] = BYTE1((uint16_t)(DCDC_Current_IN * 10));
        TxData[4] = BYTE0((uint32_t)(DCDC_Voltage_IN * DCDC_Current_IN * 10));
        TxData[5] = BYTE1((uint32_t)(DCDC_Voltage_IN * DCDC_Current_IN * 10));
        TxData[6] = BYTE2((uint32_t)(DCDC_Voltage_IN * DCDC_Current_IN * 10));
    }
    else
    {
        TxData[2] = 0;
        TxData[3] = 0;
        TxData[4] = 0;
        TxData[5] = 0;
        TxData[6] = 0;
    }

    TxData[7] = Pile_Temperature + 40;

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void BatteryPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68804;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    // TxData[0] = BYTE0((uint16_t)(Battery_ParaStructure.BatteryVOL * 10));
    // TxData[1] = BYTE1((uint16_t)(Battery_ParaStructure.BatteryVOL * 10));
    // TxData[2] = BYTE0((uint16_t)(Battery_ParaStructure.BatteryCUR * 10));
    // TxData[3] = BYTE1((uint16_t)(Battery_ParaStructure.BatteryCUR * 10));
    TxData[0] = BYTE0((uint16_t)(DCDC_Voltage_OUT * 10));
    TxData[1] = BYTE1((uint16_t)(DCDC_Voltage_OUT * 10));
    if (BAT_realtimeInfo.systemStatus != SYSTEM_STANDBY)
    {
        TxData[2] = BYTE0((uint16_t)(DCDC_Current_OUT * 10));
        TxData[3] = BYTE1((uint16_t)(DCDC_Current_OUT * 10));
    }
    else
    {
        TxData[2] = 0;
        TxData[3] = 0;
    }

    if (DCDC_Current_OUT > 0)
        TxData[4] = 1;
    else if (DCDC_Current_OUT < 0)
        TxData[4] = 2;
    else
        TxData[4] = 0;
    TxData[5] = BYTE0((uint32_t)(LoadPower * 10));
    TxData[6] = BYTE1((uint32_t)(LoadPower * 10));
    TxData[7] = BYTE2((uint32_t)(LoadPower * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void H2andFanPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68805;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(H2Pressure * 10));
    TxData[1] = BYTE1((uint16_t)(H2Pressure * 10));
    TxData[2] = BYTE0((uint16_t)FanSpeed);
    TxData[3] = BYTE1((uint16_t)FanSpeed);
    TxData[4] = BYTE0((uint16_t)(inH2Pressure * 10));
    TxData[5] = BYTE1((uint16_t)(inH2Pressure * 10));
    TxData[6] = (uint8_t)HSD_H2in_Status+ (((uint8_t)HSD_H2out_Status) << 1);
	TxData[7] = FanDuty;

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}
static void DclPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68811;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = ADC_MultiSC_Buff1[6]*0.0317 * 2;
//    TxData[1] = BYTE1((uint16_t)(H2Pressure * 10));
//    TxData[2] = BYTE0((uint16_t)FanSpeed);
//    TxData[3] = BYTE1((uint16_t)FanSpeed);
//    TxData[4] = BYTE0((uint16_t)(inH2Pressure * 10));
//    TxData[5] = BYTE1((uint16_t)(inH2Pressure * 10));
//    TxData[6] = (uint8_t)HSD_H2in_Status+ (((uint8_t)HSD_H2out_Status) << 1);
//	TxData[7] = FanDuty;

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

void CAN_20msReport(void)
{
	static uint8_t SendFlag = 0;
	
	if(Time_JumpEdge(&SendFlag,&time_20ms) != 0)
	{
		uint32_t timeout = 0xFFFFFFFF;
		uint8_t TxData[8];
		int16_t temp;
		uint32_t TxMailbox;
		CAN_TxHeaderTypeDef TxMsg;

		memset(&TxData, 0, 8);
		memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
		TxMsg.StdId = 0x111;
		TxMsg.IDE = CAN_ID_STD;
		TxMsg.RTR = CAN_RTR_DATA;
		TxMsg.DLC = 8;
		TxMsg.TransmitGlobalTime = DISABLE;

		TxData[0] = BYTE0((uint16_t)(DCDC_Voltage_IN * 10));
		TxData[1] = BYTE1((uint16_t)(DCDC_Voltage_IN * 10));
		TxData[2] = BYTE0((uint16_t)(DCDC_Current_IN * 10));
		TxData[3] = BYTE1((uint16_t)(DCDC_Current_IN * 10));
		TxData[4] = BYTE0((uint16_t)(DCDC_Voltage_OUT * 10));
		TxData[5] = BYTE1((uint16_t)(DCDC_Voltage_OUT * 10));
		temp = DCDC_Voltage_IN * DCDC_Current_IN / DCDC_Voltage_OUT;
		TxData[6] = BYTE0((temp * 10));
		TxData[7] = BYTE1((temp * 10));

		while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
			;
		if (timeout != 0)
			HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);

		TxMsg.StdId = 0x222;
		memset(&TxData, 0, 8);
		TxData[0] = (uint8_t)inH2Pressure ;
		temp = (int8_t)Pile_Temperature;
		memcpy(&TxData[1],&temp,1);
		TxData[2] = FanDuty;
		temp = (int8_t)DCDC_Current_OUT;
		memcpy(&TxData[3],&temp,1);
		TxData[4] = BAT_realtimeInfo.systemStatus;
		TxData[5] = System_ParaStructure.BugNumber;
		temp = motor_vol * motor_cur / 10;
		memcpy(&TxData[6],&temp,2);

		while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
			;
		if (timeout != 0)
			HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
		
		TxMsg.StdId = 0x333;
		memset(&TxData, 0, 8);
		temp = motor_vol;
		memcpy(&TxData[0],&temp,2);
		temp = motor_cur;
		memcpy(&TxData[2],&temp,2);
		temp = DCDC_Voltage_IN * DCDC_Current_IN * 10;
		memcpy(&TxData[4],&temp,2);
		temp = (int8_t)DC_Temperature;
		memcpy(&TxData[6],&temp,1);
		TxData[7] = DCDC_Fault_num;

		while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
			;
		if (timeout != 0)
			HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
	}
}

// 定时发送
uint8_t SendFlag = 0;
void CAN_StatusUpdata(void)
{
    SendFlag++;
    if (SendFlag >= SendTime_s)
    {
        SendFlag = 0;
        SystemPara_Transmit();
        DCDCPara_Transmit();
        PilePara_Transmit();
        BatteryPara_Transmit();
        H2andFanPara_Transmit();
    }
}

// 请求发送
void CAN_StatusUpdata1(void)
{
    SystemPara_Transmit();
    DCDCPara_Transmit();
    PilePara_Transmit();
    BatteryPara_Transmit();
    H2andFanPara_Transmit();
	DclPara_Transmit();
}

static void MixPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68806;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = FanMinSpeed1;
    TxData[1] = PileTargetTempterature + 40;
    TxData[2] = BYTE0((uint16_t)(DcDcStartVoltage * 10));
    TxData[3] = BYTE1((uint16_t)(DcDcStartVoltage * 10));
    TxData[4] = BYTE0((uint16_t)(TargetVoltage * 10));
    TxData[5] = BYTE1((uint16_t)(TargetVoltage * 10));
    TxData[6] = BYTE0((uint16_t)(CurrentIncrease * 10));
    TxData[7] = BYTE1((uint16_t)(CurrentIncrease * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void BlowPara1_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68807;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(TargetCurrent * 10));
    TxData[1] = BYTE1((uint16_t)(TargetCurrent * 10));
    TxData[2] = Blow_ParaStructure[0].Current;
    TxData[3] = Blow_ParaStructure[0].Interval;
    TxData[4] = Blow_ParaStructure[0].Time;
    TxData[5] = Blow_ParaStructure[1].Current;
    TxData[6] = Blow_ParaStructure[1].Interval;
    TxData[7] = Blow_ParaStructure[1].Time;

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}
static void BlowPara2_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68808;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = Blow_ParaStructure[2].Current;
    TxData[1] = Blow_ParaStructure[2].Interval;
    TxData[2] = Blow_ParaStructure[2].Time;
    TxData[3] = Blow_ParaStructure[3].Current;
    TxData[4] = Blow_ParaStructure[3].Interval;
    TxData[5] = Blow_ParaStructure[3].Time;
    TxData[6] = H2ContentTHMax[0];
    TxData[7] = H2ContentTHMax[1];

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void BlowPara3_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68809;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = Blow_ParaStructure[4].Current;
    TxData[1] = Blow_ParaStructure[4].Interval;
    TxData[2] = Blow_ParaStructure[4].Time;
    TxData[3] = DcTempTHMax[0] + 40;
    TxData[4] = DcTempTHMax[1] + 40;
    TxData[5] = PileTempTHMax[0] + 40;
    TxData[6] = PileTempTHMax[1] + 40;
    TxData[7] = PileTempTHMin + 40;

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void PileVoltPara1_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F6880A;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(PileVoltTHMax[0] * 10));
    TxData[1] = BYTE1((uint16_t)(PileVoltTHMax[0] * 10));
    TxData[2] = BYTE0((uint16_t)(PileVoltTHMax[1] * 10));
    TxData[3] = BYTE1((uint16_t)(PileVoltTHMax[1] * 10));
    TxData[4] = BYTE0((uint16_t)(PileVoltTHMin[0] * 10));
    TxData[5] = BYTE1((uint16_t)(PileVoltTHMin[0] * 10));
    TxData[6] = BYTE0((uint16_t)(PileVoltTHMin[1] * 10));
    TxData[7] = BYTE1((uint16_t)(PileVoltTHMin[1] * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void PileVoltPara2_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F6880B;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(PileCurrTHMax[0] * 10));
    TxData[1] = BYTE1((uint16_t)(PileCurrTHMax[0] * 10));
    TxData[2] = BYTE0((uint16_t)(PileCurrTHMax[1] * 10));
    TxData[3] = BYTE1((uint16_t)(PileCurrTHMax[1] * 10));
    TxData[4] = EvnTempTHMax[0] + 40;
    TxData[5] = EvnTempTHMax[1] + 40;
    TxData[6] = EvnTempTHMin + 40;
    if (DC_Mode == 1)
        TxData[7] |= 0x1;
    else
        TxData[7] &= 0xFE;
	
	if (EvnTempProtSW == 1)
        TxData[7] |= 0x2;
    else
        TxData[7] &= 0xFD;
	
	if (H2ConceProtSW == 1)
        TxData[7] |= 0x4;
    else
        TxData[7] &= 0xFB;
	
	if (InH2PressProtSW == 1)
        TxData[7] |= 0x8;
    else
        TxData[7] &= 0xF7;
	
	if (H2BotPrseeProtSW == 1)
        TxData[7] |= 0x10;
    else
        TxData[7] &= 0xEF;
	
    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void InH2Para_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F6880C;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(InH2PressureTHMax[0] * 10));
    TxData[1] = BYTE1((uint16_t)(InH2PressureTHMax[0] * 10));
    TxData[2] = BYTE0((uint16_t)(InH2PressureTHMax[1] * 10));
    TxData[3] = BYTE1((uint16_t)(InH2PressureTHMax[1] * 10));
    TxData[4] = BYTE0((uint16_t)(InH2PressureTHMin[0] * 10));
    TxData[5] = BYTE1((uint16_t)(InH2PressureTHMin[0] * 10));
    TxData[6] = BYTE0((uint16_t)(InH2PressureTHMin[1] * 10));
    TxData[7] = BYTE1((uint16_t)(InH2PressureTHMin[1] * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void LoadVoltPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F6880D;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(LoadVoltTHMax[0] * 10));
    TxData[1] = BYTE1((uint16_t)(LoadVoltTHMax[0] * 10));
    TxData[2] = BYTE0((uint16_t)(LoadVoltTHMax[1] * 10));
    TxData[3] = BYTE1((uint16_t)(LoadVoltTHMax[1] * 10));
    // TxData[4] = BYTE0((uint16_t)(LoadVoltTHMin[0] * 10));
    // TxData[5] = BYTE1((uint16_t)(LoadVoltTHMin[0] * 10));
    // TxData[6] = BYTE0((uint16_t)(LoadVoltTHMin[1] * 10));
    // TxData[7] = BYTE1((uint16_t)(LoadVoltTHMin[1] * 10));
	TxData[4] = BYTE0((uint16_t)((BAT_realtimeInfo.Hy_TotalWh + BAT_realtimeInfo.Hy_CurrentWh) * 10));
    TxData[5] = BYTE1((uint16_t)((BAT_realtimeInfo.Hy_TotalWh + BAT_realtimeInfo.Hy_CurrentWh) * 10));
    TxData[6] = BYTE0((uint16_t)(BAT_realtimeInfo.Hy_SOC * 10));
    TxData[7] = BYTE1((uint16_t)(BAT_realtimeInfo.Hy_SOC * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void LoadCurrPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F6880E;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = BYTE0((uint16_t)(LoadCurrTHMax[0] * 10));
    TxData[1] = BYTE1((uint16_t)(LoadCurrTHMax[0] * 10));
    TxData[2] = BYTE0((uint16_t)(HyCylinderCapacity * 10));
    TxData[3] = BYTE1((uint16_t)(HyCylinderCapacity * 10));
    TxData[4] = BYTE0((uint16_t)(H2PressureTHMin[0] * 10));
    TxData[5] = BYTE1((uint16_t)(H2PressureTHMin[0] * 10));
    TxData[6] = BYTE0((uint16_t)(H2PressureTHMin[1] * 10));
    TxData[7] = BYTE1((uint16_t)(H2PressureTHMin[1] * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void FanCurrPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F6880F;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = FanMinSpeed2;
    TxData[1] = FanMinSpeed3;
    TxData[2] = BYTE0((uint16_t)(SpeedCurrent1 * 10));
    TxData[3] = BYTE1((uint16_t)(SpeedCurrent1 * 10));
    TxData[4] = BYTE0((uint16_t)(SpeedCurrent2 * 10));
    TxData[5] = BYTE1((uint16_t)(SpeedCurrent2 * 10));
    TxData[6] = BYTE0((uint16_t)(SpeedCurrent3 * 10));
    TxData[7] = BYTE1((uint16_t)(SpeedCurrent3 * 10));

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void constVolPara_Transmit(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F68810;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 8;
    TxMsg.TransmitGlobalTime = DISABLE;

    TxData[0] = constVol1;
    TxData[1] = constPower1;
    TxData[2] = constVol2;
    TxData[3] = constPower2;
	memcpy(&TxData[4],&HW_VER,4);

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

static void CAN_ParaReturn(void)
{
    MixPara_Transmit();
    BlowPara1_Transmit();
    BlowPara2_Transmit();
    BlowPara3_Transmit();
    PileVoltPara1_Transmit();
    PileVoltPara2_Transmit();
    InH2Para_Transmit();
    LoadVoltPara_Transmit();
    LoadCurrPara_Transmit();
	FanCurrPara_Transmit();
	constVolPara_Transmit();
}

static void CAN_Response(void)
{
    uint32_t timeout = 0xFFFFFFFF;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    CAN_TxHeaderTypeDef TxMsg;

    memset(&TxData, 0, 8);
    memset(&TxMsg, 0, sizeof(CAN_TxHeaderTypeDef));
    TxMsg.ExtId = 0x18F680FF;
    TxMsg.IDE = CAN_ID_EXT;
    TxMsg.RTR = CAN_RTR_DATA;
    TxMsg.DLC = 4;
    TxMsg.TransmitGlobalTime = DISABLE;
    memcpy(TxData, &CAN_RecvID, 4);

    while ((HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0) && (timeout--))
        ;
    if (timeout != 0)
        HAL_CAN_AddTxMessage(&hcan1, &TxMsg, TxData, &TxMailbox);
}

IO_TypeDef WriteFlag;
__IO uint8_t System_RunFlag = 0;
void CanDataProce(void)
{
    switch (CAN_RecvID)
    {
    case 0x18F68800:
        // CAN_Response();
        CAN_RecvID = 0;
        CAN_StatusUpdata1();
        break;
    case 0x18F68001:
        IO_TypeStructure.byte.byte1 = CAN_RxBuff[0];
        IO_TypeStructure.byte.byte2 = CAN_RxBuff[1];
        CAN_Response();
        if (IO_TypeStructure.bit.bit7 == 1)
        {
            if(BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY || BAT_realtimeInfo.systemStatus == SYSTEM_STARTUP_FAILURE)
			{
				HSD_H2in_ctrl_DISABLE;
				HSD_H2out_ctrl_DISABLE;
				HSD_heat_ctrl_DISABLE;
				PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
				DCDC_Control(0, TestTargetVoltage, 0);
				IO_TypeStructure.io_data &= 0x40;
				BAT_realtimeInfo.systemStatus = SYSTEM_STARTING;
				System_RunFlag = 1;
			}
        }
        else
        {
            if((BAT_realtimeInfo.systemStatus == SYSTEM_RUNNING) || (BAT_realtimeInfo.systemStatus == SYSTEM_ALARM))
			{
				BAT_realtimeInfo.systemStatus = SYSTEM_SHUTTING_DOWN;
				if (System_RunFlag == 1)
					System_RunFlag = 2;
			}
        }

        if (IO_TypeStructure.bit.bit1 == 1)
        {
            BAT_realtimeInfo.systemStatus = SYSTEM_TEST;
            System_RunFlag = 0;
        }
        else if ((IO_TypeStructure.bit.bit1 == 0) && (System_RunFlag != 1) && (System_RunFlag != 2))
        {
            HSD_H2in_ctrl_DISABLE;
            HSD_H2out_ctrl_DISABLE;
            HSD_heat_ctrl_DISABLE;
            PWM_SETState(PWM_FAN_ctrl1, 25000, 0, 1);
            DCDC_Control(TestTargetCurrent, TestTargetVoltage, 0);
            IO_TypeStructure.io_data &= 0x40;
            BAT_realtimeInfo.systemStatus = SYSTEM_STANDBY;
        }
        CAN_RecvID = 0;
        break;
    case 0x18F68002:
        TestTargetVoltage = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
        TestTargetCurrent = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
        if (CAN_RxBuff[4] > 100)
            CAN_RxBuff[4] = 100;
        TestFanSpeed = CAN_RxBuff[4];
        TestBlowInterval = CAN_RxBuff[5];
        TestBlowTime = CAN_RxBuff[6];

        CAN_Response();
        CAN_RecvID = 0;
        break;
    case 0x18F68000:
        CAN_Response();
        CAN_RecvID = 0;
        CAN_ParaReturn();
        break;
    case 0x18F68003:
        DC_Mode = CAN_RxBuff[0] & 0x01;
		EvnTempProtSW = (CAN_RxBuff[0] & 0x02) >> 1;
		H2ConceProtSW = (CAN_RxBuff[0] & 0x04) >> 2;
		InH2PressProtSW = (CAN_RxBuff[0] & 0x08) >> 3;
		H2BotPrseeProtSW = (CAN_RxBuff[0] & 0x10) >> 4;
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit10 = 1;
        break;
    case 0x18F68004:
        FanMinSpeed1 = CAN_RxBuff[0];
        PileTargetTempterature = CAN_RxBuff[1] - 40;
        DcDcStartVoltage = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
        TargetVoltage = (float)(CAN_RxBuff[4] + (CAN_RxBuff[5] << 8)) * 0.1f;
//        TargetVoltage = (TargetVoltage>60?60:(TargetVoltage<30?30:TargetVoltage));
        CurrentIncrease = (float)(CAN_RxBuff[6] + (CAN_RxBuff[7] << 8)) * 0.1f;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit1 = 1;
        break;
    case 0x18F68005:
        TargetCurrent = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
//        TargetCurrent = (TargetCurrent>20?20:TargetCurrent);
        Blow_ParaStructure[0].Current = CAN_RxBuff[2];
        Blow_ParaStructure[0].Interval = CAN_RxBuff[3];
        Blow_ParaStructure[0].Time = CAN_RxBuff[4];
        Blow_ParaStructure[1].Current = CAN_RxBuff[5];
        Blow_ParaStructure[1].Interval = CAN_RxBuff[6];
        Blow_ParaStructure[1].Time = CAN_RxBuff[7];
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit2 = 1;
        break;
    case 0x18F68006:
        Blow_ParaStructure[2].Current = CAN_RxBuff[0];
        Blow_ParaStructure[2].Interval = CAN_RxBuff[1];
        Blow_ParaStructure[2].Time = CAN_RxBuff[2];
        Blow_ParaStructure[3].Current = CAN_RxBuff[3];
        Blow_ParaStructure[3].Interval = CAN_RxBuff[4];
        Blow_ParaStructure[3].Time = CAN_RxBuff[5];
        H2ContentTHMax[0] = CAN_RxBuff[6];
        H2ContentTHMax[1] = CAN_RxBuff[7];
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit3 = 1;
        break;
    case 0x18F68007:
        Blow_ParaStructure[4].Current = CAN_RxBuff[0];
        Blow_ParaStructure[4].Interval = CAN_RxBuff[1];
        Blow_ParaStructure[4].Time = CAN_RxBuff[2];
        DcTempTHMax[0] = CAN_RxBuff[3] - 40;
        DcTempTHMax[1] = CAN_RxBuff[4] - 40;
        PileTempTHMax[0] = CAN_RxBuff[5] - 40;
        PileTempTHMax[1] = CAN_RxBuff[6] - 40;
        PileTempTHMin = CAN_RxBuff[7] - 40;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit4 = 1;
        break;
    case 0x18F68008:
        PileVoltTHMax[0] = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
//        PileVoltTHMax[0] = (PileVoltTHMax[0]>30?30:PileVoltTHMax[0]);
        PileVoltTHMax[1] = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
//        PileVoltTHMax[1] = (PileVoltTHMax[1]>30?30:PileVoltTHMax[1]);
        PileVoltTHMin[0] = (float)(CAN_RxBuff[4] + (CAN_RxBuff[5] << 8)) * 0.1f;
        PileVoltTHMin[1] = (float)(CAN_RxBuff[6] + (CAN_RxBuff[7] << 8)) * 0.1f;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit5 = 1;
        break;
    case 0x18F68009:
        PileCurrTHMax[0] = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
//        PileCurrTHMax[0] = (PileCurrTHMax[0]>25?25:PileCurrTHMax[0]);
        PileCurrTHMax[1] = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
//        PileCurrTHMax[1] = (PileCurrTHMax[1]>25?25:PileCurrTHMax[1]);
        EvnTempTHMax[0] = CAN_RxBuff[4] - 40;
        EvnTempTHMax[1] = CAN_RxBuff[5] - 40;
        EvnTempTHMin = CAN_RxBuff[6] - 40;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit6 = 1;
        break;
    case 0x18F6800A:
        InH2PressureTHMax[0] = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
        InH2PressureTHMax[1] = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
        InH2PressureTHMin[0] = (float)(CAN_RxBuff[4] + (CAN_RxBuff[5] << 8)) * 0.1f;
        InH2PressureTHMin[1] = (float)(CAN_RxBuff[6] + (CAN_RxBuff[7] << 8)) * 0.1f;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit7 = 1;
        break;
    case 0x18F6800B:
        LoadVoltTHMax[0] = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
//        LoadVoltTHMax[0] = (LoadVoltTHMax[0]>80?80:LoadVoltTHMax[0]);
        LoadVoltTHMax[1] = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
//        LoadVoltTHMax[1] = (LoadVoltTHMax[1]>80?80:LoadVoltTHMax[1]);
        LoadVoltTHMin[0] = (float)(CAN_RxBuff[4] + (CAN_RxBuff[5] << 8)) * 0.1f;
        LoadVoltTHMin[1] = (float)(CAN_RxBuff[6] + (CAN_RxBuff[7] << 8)) * 0.1f;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit8 = 1;
        break;
    case 0x18F6800C:
        LoadCurrTHMax[0] = (float)(CAN_RxBuff[0] + (CAN_RxBuff[1] << 8)) * 0.1f;
//        LoadCurrTHMax[0] = (LoadCurrTHMax[0]>10?10:LoadCurrTHMax[0]);
        LoadCurrTHMax[1] = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
		HyCylinderCapacity = LoadCurrTHMax[1];
//        LoadCurrTHMax[1] = (LoadCurrTHMax[1]>10?10:LoadCurrTHMax[1]);
        H2PressureTHMin[0] = (float)(CAN_RxBuff[4] + (CAN_RxBuff[5] << 8)) * 0.1f;
        H2PressureTHMin[1] = (float)(CAN_RxBuff[6] + (CAN_RxBuff[7] << 8)) * 0.1f;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        WriteFlag.bit.bit9 = 1;
        break;
	case 0x18F6800D:
		memcpy(&TestPulseInterval,&CAN_RxBuff[0],2);
		memcpy(&TestPulseTime,&CAN_RxBuff[2],2);
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
        break;
	case 0x18F6800E:
		FanMinSpeed2 = CAN_RxBuff[0];
		FanMinSpeed3 = CAN_RxBuff[1];
		SpeedCurrent1 = (float)(CAN_RxBuff[2] + (CAN_RxBuff[3] << 8)) * 0.1f;
		SpeedCurrent2 = (float)(CAN_RxBuff[4] + (CAN_RxBuff[5] << 8)) * 0.1f;
		SpeedCurrent3 = (float)(CAN_RxBuff[6] + (CAN_RxBuff[7] << 8)) * 0.1f;
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
		WriteFlag.bit.bit11 = 1;
        break;
	case 0x18F6800F:
		constVol1 = CAN_RxBuff[0];
		constPower1 = CAN_RxBuff[1];
		constVol2 = CAN_RxBuff[2];
		constPower2 = CAN_RxBuff[3];
        memset(CAN_RxBuff, 0, 8);
        CAN_Response();
        CAN_RecvID = 0;
		WriteFlag.bit.bit12 = 1;
        break;
    default:
        CAN_RecvID = 0;
        break;
    }
    if (WriteFlag.io_data == 0xFFF)
    {
        flash_helper_update();
        WriteFlag.io_data = 0;
		flash_helper_init();
    }
}

