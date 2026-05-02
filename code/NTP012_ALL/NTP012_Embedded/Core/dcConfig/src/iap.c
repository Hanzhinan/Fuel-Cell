#ifndef __IAP_H
#define __IAP_H

#include "stm32f4xx_hal.h"

typedef enum
{
    UpdateComm1 = 0,
    UpdateComm2 = 1,
    UpdateComm3 = 2,
    UpdateComm4 = 3
} UpdateCommTypeDef;

void checkUartUpdateComm(uint8_t data);
void Change_updataFlag(uint32_t flag);

#endif




