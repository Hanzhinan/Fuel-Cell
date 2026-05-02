#ifndef FC_SYS_CONFIG_H_
#define FC_SYS_CONFIG_H_

#ifdef __cplusplus
extern "C"
{
#endif
#include "adc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"

#define FCU_VER "25071101"

#define RS485_RECEIVE_ENABLE USART_RECEIVE_ENABLE
#define RS485_SEND_ENABLE USART_SEND_ENABLE

#define PWM_FAN_ctrl1 PWM1
#define PWM_FAN_ctrl2 PWM2
#define FAN_FGcount1 PWM1
#define FAN_FGcount2 PWM2

#define SC_FCtemp SC1
#define SC_AMtemp SC2
#define SC_Press_H2 SC3
#define SC_Press_H2bottle SC4
#define SC_Press_air SC5
#define SC_Press_H2leak SC6
#define DCL_OUT_Voltage SC7

#define HSD_H2in_ctrl_ENABLE HSD1_ENABLE
#define HSD_H2in_ctrl_DISABLE HSD1_DISABLE
#define HSD_H2out_ctrl_ENABLE HSD2_ENABLE
#define HSD_H2out_ctrl_DISABLE HSD2_DISABLE
#define HSD_H2pr_ctrl_ENABLE HSD3_ENABLE
#define HSD_H2pr_ctrl_DISABLE HSD3_DISABLE
#define HSD_heat_ctrl_ENABLE HSD4_ENABLE
#define HSD_heat_ctrl_DISABLE HSD4_DISABLE

#define HSD_H2in_Status HSD1_Status
#define HSD_H2out_Status HSD2_Status
#if defined NT30AUDI_V1_0 || defined NT30AUDI_V2_0
#define DCDC_IN_V_RATIO 0.0322f
#define DCDC_IN_I_RATIO 0.061f
#define DCDC_OUT_V_RATIO 0.0317f
#define DCDC_OUT_I_RATIO 0.0134f

#define DCDC_OUT_V_D_RATIO 0.0317f
#define DCDC_L_I_RATIO 0.061f
#elif defined NT30AUDI_V2_1
#define DCDC_IN_V_RATIO 0.0322f
#define DCDC_IN_I_RATIO 0.0302f // 0.0119f //0.061f
#define DCDC_OUT_V_RATIO 0.0317f
#define DCDC_OUT_I_RATIO 0.0302f
#define DCL_OUT_V_RATIO 0.032f
#define DCDC_OUT_V_D_RATIO 0.0317f
#define DCDC_L_I_RATIO 0.02014f // 0.02014f //0.061f
#elif defined NT20AUI_V2_1
#define DCDC_IN_V_RATIO 0.0317f
#define DCDC_IN_I_RATIO 0.021f
#define DCDC_OUT_V_RATIO 0.0321f
#define DCDC_OUT_I_RATIO 0.013f
#elif defined NT20AUI_V2_0
#define DCDC_IN_V_RATIO 0.0317f
#define DCDC_IN_I_RATIO 0.019932f
#define DCDC_OUT_V_RATIO 0.0317f
#define DCDC_OUT_I_RATIO 0.01f
#endif

    // #define DCDC_IN_I_RATIO 0.019932f
    // #define DCDC_OUT_I_RATIO 0.0108f

#define DCDC_MaxCurrent 26
#define NTC_Point_Total 39

// 输入欠压保护值
#define UV_in_prot_val 2
// 输入过压保护值
#define OV_in_prot_val 40

// 输出欠压保护值
#define UV_out_prot_val 10
// 输出过压保护值
#define OV_out_prot_val 80
// 输出过流保护值
#define OC_out_I_prot_val 25
// DCL欠压保护值
#define UV_dcl_prot_val 10

#if defined NT30AUDI_V1_0 || defined NT30AUDI_V2_0 || defined NT30AUDI_V2_1
// 输入过流保护值
#define OC_in_I_prot_val 35
#elif defined NT20AUI_V2_0 || defined NT20AUI_V2_1
// 输入过流保护值
#define OC_in_I_prot_val 25
#endif

#if defined NT30AUDI_V1_0 || defined NT30AUDI_V2_0 || defined NT30AUDI_V2_1
#define UT_prot_val 70
#define OP_prot_val 550
#elif defined NT20AUI_V2_0 || defined NT20AUI_V2_1
#define UT_prot_val 70
#define OP_prot_val 330
#endif

    static const int16_t NTC_Temp_Table[NTC_Point_Total] = {
        -40, -35, -30, -25, -20, -15, -10, -5, 0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55,
        60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110, 115, 120, 125, 130, 135, 140, 145, 150};

    static const uint16_t NTC_Rvalue_Table[NTC_Point_Total] = {
        28066, 22383, 15978, 11602, 8726, 6721, 5235, 4092, 3205, 2515, 1986, 1568, 1248,
        1000, 806, 653, 533, 436, 359, 297, 247, 206, 173, 146, 124, 105,
        90, 77, 67, 58, 50, 43, 38, 33, 29, 25, 22, 19, 17};

    void LIB_get_threshold(void);

    void PWM_SETState(uint32_t Channel, uint32_t freq, uint16_t duty, char state);
    void DCDC_RESET_FULT(void);
    void SYSINTERRUPT_SETState(uint32_t freq);

    float Get_SC_Voltage(uint8_t Channel);
    int16_t Get_SC_Temp(uint8_t Channel);
    float Get_FAN_FG(uint32_t Channel);

    uint8_t DCDC_Control_30AUDI_V1_0(float Current_Taget, float Voltage_Taget, uint8_t DCDC_ONOFF_Set);
    uint8_t DCDC_Control_20AUI_V2_0(float Current_Taget, float Voltage_Taget, uint8_t DCDC_ONOFF_Set);
    uint8_t DCDC_Control_20AUI_V2_1(float Current_Taget, float Voltage_Taget, uint8_t DCDC_ONOFF_Set);

    void SystemClock_Config(void);

    void DC_Init_30AUDI_V1_0(uint32_t UART_BaudRate, uint32_t CAN_BaudRate);
    void DC_Init_20AUI_V2_1(uint32_t UART_BaudRate, uint32_t CAN_BaudRate);
    void DC_Init_20AUI_V2_0(uint32_t UART_BaudRate, uint32_t CAN_BaudRate);

    void USER_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim);

    extern volatile float DCDC_Current_IN, DCDC_Current_OUT, DCDC_Voltage_IN, DCDC_Voltage_OUT, DCL_Voltage_OUT;
    extern volatile uint8_t DCDC_RUNState, DCDC_Fault_num, DCDC_Fault_level, DC_WorkStatus;

#ifdef __cplusplus
}
#endif

#endif /* FC_SYS_CONFIG_H_ */
