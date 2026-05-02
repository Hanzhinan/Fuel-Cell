#ifndef __DC_TEST_H
#define __DC_TEST_H

#include "stm32f4xx_hal.h"
#include "sys_config.h"

void change_can_test_flag(uint8_t value);
uint8_t get_can_test_flag(void);
void reset_can_test_flag(void);

void change_uart_test_flag(uint8_t value);
uint8_t get_uart_test_flag(void);
void reset_uart_test_flag(void);

uint8_t get_dc_test_flag(void);
void change_dc_test_flag(uint8_t value);

void DC_ex_factory_test(void);
void DcTest_ProcessByte(uint8_t byte);

void test_CanDataProce(void);
void test_CAN_Filter_Init(void);
void changeCAN_Recv(uint32_t canID,uint8_t *data);

#endif


