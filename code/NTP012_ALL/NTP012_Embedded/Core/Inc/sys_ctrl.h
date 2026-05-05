#ifndef __SYS_CTRL_H
#define __SYS_CTRL_H

#include "stm32f4xx_hal.h"

#define SendTime_s 1
#define BlowPara_Num 5
#define blowNum 3

#define PileNum 1

#define BYTE0(dwTemp) (unsigned char)(dwTemp & 0xff)
#define BYTE1(dwTemp) (unsigned char)(dwTemp >> 8)
#define BYTE2(dwTemp) (unsigned char)(dwTemp >> 16)

#define PressureVol_L 0.15f                                                           // pressure sensor low voltage 0.15
#define PressureVol_H 4.5f
#define Pressure_L 0.0f
#define Pressure_H 300.0f
#define pressure_factor ((Pressure_H - Pressure_L) / (PressureVol_H - PressureVol_L))

typedef struct
{
    uint8_t SystemStatus;
    uint8_t BugNumber;
    int16_t ENVtemperature;
    uint8_t HydrogenContent;
    float SysRuntime;
} System_ParaTypeDef;

typedef struct
{
    float BatteryVOL;
    float BatteryCUR;
    uint8_t BatteryStatus;
} Battery_ParaTypeDef;

typedef struct
{
    uint8_t Current;
    uint8_t Interval;
    uint8_t Time;
} Blow_ParaTypeDef;

typedef union
{
    unsigned short io_data;
    struct
    {
        unsigned short bit1 : 1;
        unsigned short bit2 : 1;
        unsigned short bit3 : 1;
        unsigned short bit4 : 1;
        unsigned short bit5 : 1;
        unsigned short bit6 : 1;
        unsigned short bit7 : 1;
        unsigned short bit8 : 1;
        unsigned short bit9 : 1;
        unsigned short bit10 : 1;
        unsigned short bit11 : 1;
        unsigned short bit12 : 1;
        unsigned short bit13 : 1;
        unsigned short bit14 : 1;
        unsigned short bit15 : 1;
        unsigned short bit16 : 1;
    } bit;

    struct
    {
        unsigned char byte1 : 8;
        unsigned char byte2 : 8;
    } byte;

} IO_TypeDef;

typedef struct
{
    float off_time;
    float on_time;
} CycleParams;

typedef struct
{
    uint8_t manufacturer[16];
    uint8_t model[16];
    uint8_t SN[16];
    uint8_t hardwareVer[4];
    uint8_t softwareVer[4];
    uint8_t pad[4];
} BAT_baseInfo_TypeDef;

typedef enum
{
    SYSTEM_STANDBY = 0,
    SYSTEM_SELF_TESTING = 1,
    SYSTEM_STARTING = 2,
    SYSTEM_RUNNING = 3,
    SYSTEM_SHUTTING_DOWN = 4,
    SYSTEM_SHUTDOWN = 5,
    SYSTEM_PROTECT_SHUTDOWN = 11,
    SYSTEM_CRITICAL_SHUTDOWN = 12,
    SYSTEM_ALARM = 15,
    SYSTEM_STARTUP_FAILURE = 17,
    SYSTEM_TEST = 100
} System_Status;

typedef enum
{
    HyCylinderReplace = 0x01,
    HyCylinderOverPressure = 0x02,
    HyCylinderLeak = 0x04,
    Hy_OverTemp = 0x08,
    Hy_UnderVol = 0x10,
    Hy_FanError = 0x20
} systemFault;

typedef struct
{
    System_Status systemStatus;
    uint8_t systemState;
    uint8_t Hy_SOC;
    uint8_t FcuState;
    uint8_t DcState;
    uint16_t OutVoltage;
    uint16_t OutCurrent;
    uint16_t DcErrFlag;
    uint16_t FcuErrCode;
    uint16_t DcOutVoltage;
    uint16_t DcOutCurrent;
    uint16_t Temperature;
    uint16_t H2Concentration;
    uint8_t Pad[8];
    uint16_t Hy_TotalWh;
    float Hy_CurrentWh;
} BAT_realtimeInfo_TypeDef;

void System_RunOrStop(void);
void Init_BAT_Info(void);
void Pulse_GPIO_Init(void);

void EnterSleep(void);

float PressureSamp(uint8_t channel);
void System_StatusSW(void);
void updateRunCurrent(uint16_t vol, uint16_t cur);

extern BAT_realtimeInfo_TypeDef BAT_realtimeInfo;
extern BAT_baseInfo_TypeDef BAT_baseInfo;
extern IO_TypeDef GEN_CMD;
extern uint16_t HyCylinderCapacity;
extern uint8_t HyControl;
extern uint8_t DC_Mode;

extern uint8_t sys_error;

extern System_ParaTypeDef System_ParaStructure;
extern Battery_ParaTypeDef Battery_ParaStructure;
extern uint32_t LoadPower;
extern float inH2Pressure, H2Pressure;
extern float FanSpeed;
extern int16_t DC_Temperature, Pile_Temperature;
extern uint8_t FanDuty;

extern uint8_t FanMinSpeed1, FanMinSpeed2, FanMinSpeed3;
extern float SpeedCurrent1, SpeedCurrent2, SpeedCurrent3;
extern int16_t PileTargetTempterature;
extern float DcDcStartVoltage;
extern float CurrentIncrease;
extern float TargetVoltage;
extern float TargetCurrent;
extern Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num];
extern uint8_t System_Start;
extern int16_t DcTempTHMax[2], PileTempTHMax[2], PileTempTHMin, EvnTempTHMax[2], EvnTempTHMin;
extern uint8_t H2ContentTHMax[2];
extern float PileCurrTHMax[2], PileVoltTHMax[2], PileVoltTHMin[2], H2PressureTHMin[2];
extern float InH2PressureTHMax[2], InH2PressureTHMin[2], LoadVoltTHMax[2], LoadVoltTHMin[2], LoadCurrTHMax[2];
extern uint8_t constVol1, constPower1, constVol2, constPower2;
extern uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW;

extern float TestTargetVoltage;
extern float TestTargetCurrent;
extern IO_TypeDef IO_TypeStructure;
extern uint8_t TestFanSpeed, TestBlowInterval, TestBlowTime;
extern uint16_t TestPulseInterval, TestPulseTime;

typedef enum
{
    UI_START_BLOCK_NONE = 0U,
    UI_START_BLOCK_STACK_VOLTAGE_LOW = 1U,
    UI_START_BLOCK_IN_H2_PRESSURE_LOW = 2U,
    UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT = 3U,
    UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT = 4U,
    UI_START_BLOCK_VALVE_STATE_NOT_READY = 5U,
    UI_START_BLOCK_BLOW_NOT_COMPLETE = 6U,
    UI_START_BLOCK_DCDC_NOT_ALLOWED = 7U,
    UI_START_BLOCK_ENV_TEMP_SENSOR_FAULT = 8U,
    UI_START_BLOCK_BOTTLE_H2_PRESSURE_SENSOR_FAULT = 9U,
    UI_START_BLOCK_STARTUP_FAILURE_LATCHED = 10U
} UiStartBlockReason;

typedef enum
{
    UI_RESET_REASON_NONE = 0U,
    UI_RESET_REASON_CMD_RESET = 1U,
    UI_RESET_REASON_EMERGENCY_STOP = 2U,
    UI_RESET_REASON_PROTECT_SHUTDOWN = 3U,
    UI_RESET_REASON_STARTUP_FAILURE = 4U
} UiResetReason;

#define UI_SENSOR_SELF_CHECK_STACK_TEMP_OK          0x0001U
#define UI_SENSOR_SELF_CHECK_IN_H2_PRESSURE_OK      0x0002U
#define UI_SENSOR_SELF_CHECK_ENV_TEMP_OK            0x0004U
#define UI_SENSOR_SELF_CHECK_BOTTLE_H2_PRESSURE_OK  0x0008U

#define UI_START_CONDITION_STACK_VOLTAGE_OK             0x0001U
#define UI_START_CONDITION_IN_H2_PRESSURE_OK            0x0002U
#define UI_START_CONDITION_STACK_TEMP_SENSOR_OK         0x0004U
#define UI_START_CONDITION_IN_H2_PRESSURE_SENSOR_OK     0x0008U
#define UI_START_CONDITION_INTAKE_VALVE_OK              0x0010U
#define UI_START_CONDITION_EXHAUST_VALVE_OK             0x0020U
#define UI_START_CONDITION_BLOW_COMPLETE                0x0040U
#define UI_START_CONDITION_DCDC_START_ALLOWED           0x0080U
#define UI_START_CONDITION_ENV_TEMP_SENSOR_OK           0x0100U
#define UI_START_CONDITION_BOTTLE_H2_PRESSURE_SENSOR_OK 0x0200U

extern uint8_t ui_stack_temp_sensor_ok;
extern uint8_t ui_in_h2_pressure_sensor_ok;
extern uint8_t ui_env_temp_sensor_ok;
extern uint8_t ui_bottle_h2_pressure_sensor_ok;
extern uint8_t ui_blow_complete;
extern uint8_t ui_dcdc_input_voltage_ok;
extern uint8_t ui_dcdc_start_allowed;
extern uint16_t ui_sensor_self_check_bits;
extern uint16_t ui_start_condition_bits;
extern uint16_t ui_start_block_reason;
extern uint16_t ui_reset_reason;

extern uint16_t motor_vol, motor_cur;

extern void DCDC_Start(void);
extern void DCDC_Stop(void);
extern void DCDC_SoftStop(void);

#endif
