#ifndef __ECU_HADNLE_H
#define __ECU_HADNLE_H

#include <string.h>

#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_ctrl.h"
#include "tim.h"
#include "usart.h"
#include "flash_helper.h"

#define H2BMS_Addr 0xF1
#define MOTOR_Addr 0x10

#define FCU_Addr 0xA5

#define FCU_Type "30UD"

#define FCU_hardwareVer "21"
#define FCU_wakeup "2"//0:standby  1:开关   2：sleep通信唤醒
#define FCU_dclType "12"
#define FCU_softwareTime "250606"
#define FCU_softwareVer "01"

typedef enum
{
    WAIT_HEADER1,
    WAIT_HEADER2,
    WAIT_ADDRESS,
    WAIT_COMMAND,
    WAIT_LENGTH,
    WAIT_DATA,
    WAIT_CHECKSUM
} ParseState;

typedef struct
{
    uint8_t address;
    uint8_t command;
    uint8_t length;
    uint8_t data[255]; // 根据实际需求调整大小
    uint8_t checksum;
} SerialFrame;


void SerialProtocol_ProcessByte(uint8_t byte);
void SerialProtocol_Reset(void);
void HyBMS_Callback(void);

#endif
