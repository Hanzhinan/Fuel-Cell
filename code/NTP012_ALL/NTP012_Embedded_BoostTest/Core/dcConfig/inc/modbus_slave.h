/*
*********************************************************************************************************
*
*	模块名称 : MODEBUS 通信模块 (从站）
*	文件名称 : modbus_slave.h
*	版    本 : V1.4
*	说    明 : 头文件
*
*	Copyright (C), 2015-2016, 安富莱电子 www.armfly.com
*
*********************************************************************************************************
*/

#ifndef __MODBUY_SLAVE_H
#define __MODBUY_SLAVE_H

#include "stm32f4xx_hal.h"

#define SADDR485	1
#define SBAUD485    115200

/* 01H 读强制单线圈 */
/* 05H 写强制单线圈 */
#define REG_D01		0x0101
#define REG_D02		0x0102
#define REG_D03		0x0103
#define REG_D04		0x0104
#define REG_DXX 	REG_D04

/* 02H 读取输入状态 */
#define REG_T01		0x0201
#define REG_T02		0x0202
#define REG_T03		0x0203
#define REG_TXX		REG_T03

/* 03H 读保持寄存器 */
/* 06H 写保持寄存器 */
/* 10H 写多个保存寄存器 */
#define SLAVE_REG_P01		0x0301
#define SLAVE_REG_P02		0x0302
#define SLAVE_REG_P03		0x0303
#define SLAVE_REG_P04		0x0304
#define SLAVE_REG_P05		0x0305
#define SLAVE_REG_P06		0x0306
#define SLAVE_REG_P07		0x0307
#define SLAVE_REG_P08		0x0308
#define SLAVE_REG_P09		0x0309
#define SLAVE_REG_P10		0x030A
#define SLAVE_REG_P11		0x030B
#define SLAVE_REG_P12		0x030C
#define SLAVE_REG_P13		0x030D
#define SLAVE_REG_P14		0x030E
#define SLAVE_REG_P15		0x030F
#define SLAVE_REG_P16		0x0310
#define SLAVE_REG_P17		0x0311
#define SLAVE_REG_P18		0x0312
#define SLAVE_REG_P19		0x0313
#define SLAVE_REG_P20		0x0314
#define SLAVE_REG_P21		0x0315

#define SLAVE_REG_P101		0x0401
#define SLAVE_REG_P102		0x0402
#define SLAVE_REG_P103		0x0403
#define SLAVE_REG_P104		0x0404
#define SLAVE_REG_P105		0x0405
#define SLAVE_REG_P106		0x0406
#define SLAVE_REG_P107		0x0407
#define SLAVE_REG_P108		0x0408
#define SLAVE_REG_P109		0x0409
#define SLAVE_REG_P110		0x040A
#define SLAVE_REG_P111		0x040B
#define SLAVE_REG_P112		0x040C
#define SLAVE_REG_P113		0x040D
#define SLAVE_REG_P114		0x040E
#define SLAVE_REG_P115		0x040F
#define SLAVE_REG_P116		0x0410
#define SLAVE_REG_P117		0x0411
#define SLAVE_REG_P118		0x0412
#define SLAVE_REG_P119		0x0413
#define SLAVE_REG_P120		0x0414
#define SLAVE_REG_P121		0x0415
#define SLAVE_REG_P122		0x0416
#define SLAVE_REG_P123		0x0417
#define SLAVE_REG_P124		0x0418
#define SLAVE_REG_P125		0x0419
#define SLAVE_REG_P126		0x041A
#define SLAVE_REG_P127		0x041B
#define SLAVE_REG_P128		0x041C
#define SLAVE_REG_P129		0x041D
#define SLAVE_REG_P130		0x041E
#define SLAVE_REG_P131		0x041F
#define SLAVE_REG_P132		0x0420
#define SLAVE_REG_P133		0x0421
#define SLAVE_REG_P134		0x0422
#define SLAVE_REG_P135		0x0423
#define SLAVE_REG_P136		0x0424
#define SLAVE_REG_P137		0x0425
#define SLAVE_REG_P138		0x0426
#define SLAVE_REG_P139		0x0427
#define SLAVE_REG_P140		0x0428
#define SLAVE_REG_P141		0x0429
#define SLAVE_REG_P142		0x042A

#define SLAVE_REG_P201		0x0101
#define SLAVE_REG_P202		0x0102
#define SLAVE_REG_P203		0x0103
#define SLAVE_REG_P204		0x0104
#define SLAVE_REG_P205		0x0105

/* 04H 读取输入寄存器(模拟信号) */
#define REG_A01		0x0401
#define REG_AXX		REG_A01


/* RTU 应答代码 */
#define RSP_OK				0		/* 成功 */
#define RSP_ERR_CMD			0x01	/* 不支持的功能码 */
#define RSP_ERR_REG_ADDR	0x02	/* 寄存器地址错误 */
#define RSP_ERR_VALUE		0x03	/* 数据值域错误 */
#define RSP_ERR_WRITE		0x04	/* 写入失败 */

#define S_RX_BUF_SIZE		255
#define S_TX_BUF_SIZE		255

typedef struct
{
	uint8_t RxBuf[S_RX_BUF_SIZE];
	uint8_t RxCount;
	uint8_t RxStatus;
	uint8_t RxNewFlag;

	uint8_t RspCode;

	uint8_t TxBuf[S_TX_BUF_SIZE];
	uint8_t TxCount;
}MODS_T;

typedef struct
{
	/* 03H 06H 读写保持寄存器 */
	uint16_t P01;
	uint16_t P02;

	/* 04H 读取模拟量寄存器 */
	uint16_t A01;

	/* 01H 05H 读写单个强制线圈 */
	uint16_t D01;
	uint16_t D02;
	uint16_t D03;
	uint16_t D04;

}VAR_T;

void MODS_Poll(void);
void MODS_RxTimeOut(void);
void MODS_ReciveNew(uint8_t _byte);
void test_MODS_Poll(void);
void test_MODS_RxTimeOut(void);
void test_MODS_ReciveNew(uint8_t _byte);

extern MODS_T g_tModS;
extern VAR_T g_tVar;
#endif

/***************************** 安富莱电子 www.armfly.com (END OF FILE) *********************************/
