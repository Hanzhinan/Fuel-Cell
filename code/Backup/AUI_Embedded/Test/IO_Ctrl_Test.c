/* Includes ------------------------------------------------------------------------*/
#include "gpio.h"
#include "tim.h"

#if MOUDLE_TEST_ENABLE

/* Test Funcation ------------------------------------------------------------------*/
// High-side control IO test
void IO_test(void)
{
    HAL_GPIO_TogglePin(GPIOB, HSD_INH2_Pin|HSD_OUTH2_Pin|HSD_HEATING_FILM_Pin|DC_FAN_ENABLE_Pin);
	HAL_Delay(1000);
    HAL_GPIO_TogglePin(GPIOB, HSD_INH2_Pin|HSD_OUTH2_Pin|HSD_HEATING_FILM_Pin|DC_FAN_ENABLE_Pin);
	HAL_Delay(1000);
}


#endif
