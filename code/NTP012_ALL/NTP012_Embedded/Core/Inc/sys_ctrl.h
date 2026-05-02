#ifndef __SYS_CTRL_H
#define __SYS_CTRL_H

#include "stm32f4xx_hal.h"

#define SendTime_s 1   // ��ʱ���͸���
#define BlowPara_Num 5 // ��ɨ��������
#define blowNum 3      // �ϵ紵ɨ����

#define PileNum 1 // ��ѵ�Ƭ��?

#define BYTE0(dwTemp) (unsigned char)(dwTemp & 0xff)
#define BYTE1(dwTemp) (unsigned char)(dwTemp >> 8)
#define BYTE2(dwTemp) (unsigned char)(dwTemp >> 16)

// ѹ������������
#define PressureVol_L 0.15f                                                           // ��ѹ���� 0.5
#define PressureVol_H 4.5f                                                            // ��ѹ����
#define Pressure_L 0.0f                                                               // ѹ������
#define Pressure_H 300.0f                                                             // ѹ������
#define pressure_factor ((Pressure_H - Pressure_L) / (PressureVol_H - PressureVol_L)) // ѹ��ϵ��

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

// ���ڲ����ṹ��
typedef struct
{
    float off_time; // �ر�ʱ�� (��)
    float on_time;  // ����ʱ�� (��)
} CycleParams;

typedef struct
{
    uint8_t manufacturer[16]; // �������ƣ�ASCII�ַ�������16λ��0
    uint8_t model[16];        // BMS�ͺţ�ASCII�ַ�������16λ��0
    uint8_t SN[16];           // BMS���ţ�ASCII�ַ�������16λ��0
    uint8_t hardwareVer[4];   // BMSӲ���汾
    uint8_t softwareVer[4];   // BMS�����?
    uint8_t pad[4];           // Э��汾�ţ���ֵ�̶��?��
} BAT_baseInfo_TypeDef;

// ϵͳ״̬ö��
typedef enum
{
    SYSTEM_STANDBY = 0,            // �Լ���ɴ���?
    SYSTEM_SELF_TESTING = 1,       // �Լ���
    SYSTEM_STARTING = 2,           // ������
    SYSTEM_RUNNING = 3,            // ������
    SYSTEM_SHUTTING_DOWN = 4,      // �ػ���
    SYSTEM_SHUTDOWN = 5,           // �ػ����?
    SYSTEM_PROTECT_SHUTDOWN = 11,  // �����ػ�
    SYSTEM_CRITICAL_SHUTDOWN = 12, // ���عػ�
    SYSTEM_ALARM = 15,             // ����
    SYSTEM_STARTUP_FAILURE = 17,   // ��������
    SYSTEM_TEST = 100              // ϵͳ����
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
    uint8_t systemState;      // ϵͳ״̬ 0�����������쳣
    uint8_t Hy_SOC;           // H2SOC ��λ��1%
    uint8_t FcuState;         // FCU״̬ 0�����������쳣
    uint8_t DcState;          // DC״̬ 0�����������쳣
    uint16_t OutVoltage;      // ��������ѹ ��λ��0.1v
    uint16_t OutCurrent;      // ���������� ��λ��0.1A
    uint16_t DcErrFlag;       // DC������?0�����������쳣
    uint16_t FcuErrCode;      // FCU������ 0�����������쳣
    uint16_t DcOutVoltage;    // DC������?��λ��0.1V
    uint16_t DcOutCurrent;    // DC�������?��λ��0.1A
    uint16_t Temperature;     // ����¶�?��λ��1���϶�
    uint16_t H2Concentration; // H2CŨ�� ��λ��1PPM  ��
    uint8_t Pad[8];           // Ԥ��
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

extern uint16_t motor_vol, motor_cur;

extern void DCDC_Start(void);
extern void DCDC_Stop(void);
extern void DCDC_SoftStop(void);

#endif
