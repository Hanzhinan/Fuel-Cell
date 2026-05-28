#ifndef __SYS_CTRL_H
#define __SYS_CTRL_H

#include "stm32f4xx_hal.h"

#define SendTime_s 1   // 定时发送个数
#define BlowPara_Num 5 // 吹扫参数个数
#define blowNum 3      // 上电吹扫次数

#define PileNum 1 // 电堆的片数

#define BYTE0(dwTemp) (unsigned char)(dwTemp & 0xff)
#define BYTE1(dwTemp) (unsigned char)(dwTemp >> 8)
#define BYTE2(dwTemp) (unsigned char)(dwTemp >> 16)

// 压力传感器参数
#define PressureVol_L 0.15f                                                           // 电压下限 0.5
#define PressureVol_H 4.5f                                                            // 电压上限
#define Pressure_L 0.0f                                                               // 压力下限
#define Pressure_H 300.0f                                                             // 压力上限
#define pressure_factor ((Pressure_H - Pressure_L) / (PressureVol_H - PressureVol_L)) // 压力系数

typedef struct
{
    float SetTemp;    // 定义设定值
    float ActualTemp; // 定义实际值
    float err;        // 定义偏差值
    float err_last;   // 定义上一个偏差值
    float Kp, Ki, Kd; // 定义比例、积分、微分系数
    float result;     // pid计算结果
    float integral;   // 定义积分值
    uint32_t last_time;
} pid_p;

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

// 周期参数结构体
typedef struct
{
    float off_time; // 关闭时间 (秒)
    float on_time;  // 开启时间 (秒)
} CycleParams;

typedef struct
{
    uint8_t manufacturer[16]; // 厂家名称，ASCII字符，不够16位补0
    uint8_t model[16];        // BMS型号，ASCII字符，不够16位补0
    uint8_t SN[16];           // BMS串号，ASCII字符，不够16位补0
    uint8_t hardwareVer[4];   // BMS硬件版本
    uint8_t softwareVer[4];   // BMS软件版本
    uint8_t pad[4];           // 协议版本号（该值固定为1）
} BAT_baseInfo_TypeDef;

// 系统状态枚举
typedef enum
{
    SYSTEM_STANDBY = 0,            // 自检完成待机
    SYSTEM_SELF_TESTING = 1,       // 自检中
    SYSTEM_STARTING = 2,           // 开机中
    SYSTEM_RUNNING = 3,            // 运行中
    SYSTEM_SHUTTING_DOWN = 4,      // 关机中
    SYSTEM_SHUTDOWN = 5,           // 关机完成
    SYSTEM_PROTECT_SHUTDOWN = 11,  // 保护关机
    SYSTEM_CRITICAL_SHUTDOWN = 12, // 严重关机
    SYSTEM_ALARM = 15,             // 报警
    SYSTEM_STARTUP_FAILURE = 17,   // 开机故障
    SYSTEM_TEST = 100              // 系统测试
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
    uint8_t systemState;      // 系统状态 0正常，其他异常
    uint8_t Hy_SOC;           // H2SOC 单位：1%
    uint8_t FcuState;         // FCU状态 0正常，其他异常
    uint8_t DcState;          // DC状态 0正常，其他异常
    uint16_t OutVoltage;      // 电堆输出电压 单位：0.1v
    uint16_t OutCurrent;      // 电堆输出电流 单位：0.1A
    uint16_t DcErrFlag;       // DC错误标志 0正常，其他异常
    uint16_t FcuErrCode;      // FCU错误码 0正常，其他异常
    uint16_t DcOutVoltage;    // DC输出电压 单位：0.1V
    uint16_t DcOutCurrent;    // DC输出电流 单位：0.1A
    uint16_t Temperature;     // 电堆温度 单位：1摄氏度
    uint16_t H2Concentration; // H2C浓度 单位：1PPM  空
    uint8_t Pad[8];           // 预留
    uint16_t Hy_TotalWh;
    float Hy_CurrentWh;
} BAT_realtimeInfo_TypeDef;

void System_RunOrStop(void);
void temp_pid_Init(void);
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
