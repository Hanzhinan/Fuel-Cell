#ifndef __SYS_CTRL_H
#define __SYS_CTRL_H

#include "stm32f4xx_hal.h"

#define SendTime_s 1      /* 数据发送周期，单位 s */
#define BlowPara_Num 5    /* 吹扫参数组数量 */
#define blowNum 3         /* 启动吹扫次数 */

#define PileNum 1         /* 电堆数量 */

#define DCDC_POWER_SUPPLY_TEST_ENABLE 1U              /* 电源单测 DCDC 模式开关：1=屏蔽电堆/氢气流程，0=正常电堆流程 */
#define DCDC_POWER_SUPPLY_START_VOLTAGE_V 18.0f       /* 电源单测模式下允许启动 DCDC 的输入电压阈值，单位 V */
#define DCDC_POWER_SUPPLY_START_STABLE_TICKS 30U      /* 电源单测模式下输入电压需连续稳定的 100ms tick 数，30=约 3s */

#define BYTE0(dwTemp) (unsigned char)(dwTemp & 0xff)  /* 取 32 位数据第 0 字节 */
#define BYTE1(dwTemp) (unsigned char)(dwTemp >> 8)    /* 取 32 位数据第 1 字节 */
#define BYTE2(dwTemp) (unsigned char)(dwTemp >> 16)   /* 取 32 位数据第 2 字节 */

#define PressureVol_L 0.15f                           /* 压力传感器有效电压下限，单位 V */
#define PressureVol_H 4.5f                            /* 压力传感器有效电压上限，单位 V */
#define Pressure_L 0.0f                               /* 压力换算量程下限 */
#define Pressure_H 300.0f                             /* 压力换算量程上限 */
#define pressure_factor ((Pressure_H - Pressure_L) / (PressureVol_H - PressureVol_L)) /* 压力电压换算系数 */

/* 系统参数缓存：保存系统状态、故障码、环境温度、氢浓度和运行时间。 */
typedef struct
{
    uint8_t SystemStatus;     /* 系统状态原始值 */
    uint8_t BugNumber;        /* 当前故障/报警码 */
    int16_t ENVtemperature;   /* 环境温度，单位按采样函数输出 */
    uint8_t HydrogenContent;  /* 氢气浓度采样值 */
    float SysRuntime;         /* 系统累计运行时间 */
} System_ParaTypeDef;

/* 电池参数缓存：保存电池电压、电流和状态。 */
typedef struct
{
    float BatteryVOL;         /* 电池电压 */
    float BatteryCUR;         /* 电池电流 */
    uint8_t BatteryStatus;    /* 电池状态 */
} Battery_ParaTypeDef;

/* 吹扫参数：电流、间隔、持续时间。 */
typedef struct
{
    uint8_t Current;          /* 吹扫电流/强度参数 */
    uint8_t Interval;         /* 吹扫间隔参数 */
    uint8_t Time;             /* 吹扫持续时间参数 */
} Blow_ParaTypeDef;

/* IO 控制字：既可按 16bit 整体访问，也可按 bit/byte 拆分访问。 */
typedef union
{
    unsigned short io_data;   /* 16bit IO 原始控制字 */
    struct
    {
        unsigned short bit1 : 1;   /* IO 控制位 1 */
        unsigned short bit2 : 1;   /* IO 控制位 2 */
        unsigned short bit3 : 1;   /* IO 控制位 3 */
        unsigned short bit4 : 1;   /* IO 控制位 4 */
        unsigned short bit5 : 1;   /* IO 控制位 5 */
        unsigned short bit6 : 1;   /* IO 控制位 6 */
        unsigned short bit7 : 1;   /* IO 控制位 7 */
        unsigned short bit8 : 1;   /* IO 控制位 8 */
        unsigned short bit9 : 1;   /* IO 控制位 9 */
        unsigned short bit10 : 1;  /* IO 控制位 10 */
        unsigned short bit11 : 1;  /* IO 控制位 11 */
        unsigned short bit12 : 1;  /* IO 控制位 12 */
        unsigned short bit13 : 1;  /* IO 控制位 13 */
        unsigned short bit14 : 1;  /* IO 控制位 14 */
        unsigned short bit15 : 1;  /* IO 控制位 15 */
        unsigned short bit16 : 1;  /* IO 控制位 16 */
    } bit;

    struct
    {
        unsigned char byte1 : 8;   /* 低字节 */
        unsigned char byte2 : 8;   /* 高字节 */
    } byte;

} IO_TypeDef;

/* 脉冲周期参数：关闭时间和开启时间。 */
typedef struct
{
    float off_time;           /* 脉冲关闭持续时间 */
    float on_time;            /* 脉冲开启持续时间 */
} CycleParams;

/* 设备基础信息：用于上位机展示设备型号、序列号和版本。 */
typedef struct
{
    uint8_t manufacturer[16]; /* 厂商名称 */
    uint8_t model[16];        /* 设备型号 */
    uint8_t SN[16];           /* 设备序列号 */
    uint8_t hardwareVer[4];   /* 硬件版本 */
    uint8_t softwareVer[4];   /* 软件版本 */
    uint8_t pad[4];           /* 对齐预留 */
} BAT_baseInfo_TypeDef;

/* 系统状态枚举：供状态机和上位机共同识别当前阶段。 */
typedef enum
{
    SYSTEM_STANDBY = 0,             /* 待机 */
    SYSTEM_SELF_TESTING = 1,        /* 自检中 */
    SYSTEM_STARTING = 2,            /* 启动中 */
    SYSTEM_RUNNING = 3,             /* 运行中 */
    SYSTEM_SHUTTING_DOWN = 4,       /* 正在关机 */
    SYSTEM_SHUTDOWN = 5,            /* 已关机 */
    SYSTEM_PROTECT_SHUTDOWN = 11,   /* 保护关机 */
    SYSTEM_CRITICAL_SHUTDOWN = 12,  /* 严重故障关机 */
    SYSTEM_ALARM = 15,              /* 报警降额/告警运行 */
    SYSTEM_STARTUP_FAILURE = 17,    /* 启动失败 */
    SYSTEM_TEST = 100               /* 测试模式 */
} System_Status;

/* 系统故障位定义：用于组合表示氢瓶、温度、电压、风扇等故障。 */
typedef enum
{
    HyCylinderReplace = 0x01,       /* 氢瓶更换 */
    HyCylinderOverPressure = 0x02,  /* 氢瓶过压 */
    HyCylinderLeak = 0x04,          /* 氢气泄漏 */
    Hy_OverTemp = 0x08,             /* 氢系统过温 */
    Hy_UnderVol = 0x10,             /* 氢系统欠压 */
    Hy_FanError = 0x20              /* 风扇故障 */
} systemFault;

/* 实时信息结构体：周期采样后提供给通信层和 UI。 */
typedef struct
{
    System_Status systemStatus;     /* 当前系统状态 */
    uint8_t systemState;            /* 子状态/原始状态缓存 */
    uint8_t Hy_SOC;                 /* 氢气剩余百分比 */
    uint8_t FcuState;               /* 燃料电池控制器状态 */
    uint8_t DcState;                /* DCDC 状态 */
    uint16_t OutVoltage;            /* 电堆/输入电压，倍率按通信层约定 */
    uint16_t OutCurrent;            /* 电堆/输入电流，倍率按通信层约定 */
    uint16_t DcErrFlag;             /* DCDC 故障码 */
    uint16_t FcuErrCode;            /* 燃料电池故障码 */
    uint16_t DcOutVoltage;          /* DCDC 输出电压，倍率按通信层约定 */
    uint16_t DcOutCurrent;          /* DCDC 输出电流，倍率按通信层约定 */
    uint16_t Temperature;           /* 电堆温度 */
    uint16_t H2Concentration;       /* 氢气浓度 */
    uint8_t Pad[8];                 /* 通信结构预留 */
    uint16_t Hy_TotalWh;            /* 累计能量 Wh */
    float Hy_CurrentWh;             /* 当前运行能量 Wh */
} BAT_realtimeInfo_TypeDef;

void System_RunOrStop(void);                       /* 系统启停入口，旧接口保留 */
void Init_BAT_Info(void);                          /* 初始化基础信息、实时信息和诊断模块 */
void Pulse_GPIO_Init(void);                        /* 初始化测试脉冲 GPIO */

void EnterSleep(void);                             /* 进入低功耗/休眠流程 */

float PressureSamp(uint8_t channel);               /* 压力采样换算 */
void System_StatusSW(void);                        /* 主系统状态机 */
void updateRunCurrent(uint16_t vol, uint16_t cur); /* 根据目标电压电流计算 DCDC 运行电流 */

extern BAT_realtimeInfo_TypeDef BAT_realtimeInfo;  /* 实时信息全局缓存 */
extern BAT_baseInfo_TypeDef BAT_baseInfo;          /* 设备基础信息全局缓存 */
extern IO_TypeDef GEN_CMD;                         /* 通用 IO 命令控制字 */
extern uint16_t HyCylinderCapacity;                /* 氢瓶容量参数 */
extern uint8_t HyControl;                          /* 氢系统控制标志 */
extern uint8_t DC_Mode;                            /* DCDC 工作模式 */

extern uint8_t sys_error;                          /* 系统错误标志 */

extern System_ParaTypeDef System_ParaStructure;    /* 系统参数全局缓存 */
extern Battery_ParaTypeDef Battery_ParaStructure;  /* 电池参数全局缓存 */
extern uint32_t LoadPower;                         /* 负载功率 */
extern float inH2Pressure, H2Pressure;             /* 进氢压力、氢瓶压力 */
extern float FanSpeed;                             /* 风扇转速反馈 */
extern int16_t DC_Temperature, Pile_Temperature;   /* DCDC 温度、电堆温度 */
extern uint8_t FanDuty;                            /* 风扇占空比 */

extern uint8_t FanMinSpeed1, FanMinSpeed2, FanMinSpeed3; /* 风扇分段最小占空比参数 */
extern float SpeedCurrent1, SpeedCurrent2, SpeedCurrent3; /* 风扇分段电流阈值参数 */
extern int16_t PileTargetTempterature;             /* 电堆目标温度 */
extern float DcDcStartVoltage;                     /* DCDC 启动电压阈值 */
extern float CurrentIncrease;                      /* 电流爬升斜率 */
extern float TargetVoltage;                        /* DCDC 目标电压 */
extern float TargetCurrent;                        /* DCDC 目标电流 */
extern Blow_ParaTypeDef Blow_ParaStructure[BlowPara_Num]; /* 吹扫参数数组 */
extern uint8_t System_Start;                       /* 系统启停命令状态 */
extern int16_t DcTempTHMax[2], PileTempTHMax[2], PileTempTHMin, EvnTempTHMax[2], EvnTempTHMin; /* 温度保护阈值 */
extern uint8_t H2ContentTHMax[2];                  /* 氢浓度保护阈值 */
extern float PileCurrTHMax[2], PileVoltTHMax[2], PileVoltTHMin[2], H2PressureTHMin[2]; /* 电堆和氢瓶保护阈值 */
extern float InH2PressureTHMax[2], InH2PressureTHMin[2], LoadVoltTHMax[2], LoadVoltTHMin[2], LoadCurrTHMax[2]; /* 进氢与负载保护阈值 */
extern uint8_t constVol1, constPower1, constVol2, constPower2; /* 恒功率分段参数 */
extern uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW; /* 保护功能开关 */

extern float TestTargetVoltage;                    /* 测试模式目标电压 */
extern float TestTargetCurrent;                    /* 测试模式目标电流 */
extern IO_TypeDef IO_TypeStructure;                /* 测试模式 IO 控制字 */
extern uint8_t TestFanSpeed, TestBlowInterval, TestBlowTime; /* 测试模式风扇和吹扫参数 */
extern uint16_t TestPulseInterval, TestPulseTime;  /* 测试模式脉冲间隔和脉冲时间 */

/* UI 启动阻塞原因枚举：让前端不用根据多个模拟量猜原因。 */
typedef enum
{
    UI_START_BLOCK_NONE = 0U,                        /* 无阻塞 */
    UI_START_BLOCK_STACK_VOLTAGE_LOW = 1U,           /* 电堆/DCDC 输入电压低 */
    UI_START_BLOCK_IN_H2_PRESSURE_LOW = 2U,          /* 进氢压力低 */
    UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT = 3U,     /* 电堆温度传感器故障 */
    UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT = 4U, /* 进氢压力传感器故障 */
    UI_START_BLOCK_VALVE_STATE_NOT_READY = 5U,       /* 阀状态未就绪 */
    UI_START_BLOCK_BLOW_NOT_COMPLETE = 6U,           /* 吹扫未完成 */
    UI_START_BLOCK_DCDC_NOT_ALLOWED = 7U,            /* DCDC 不允许启动 */
    UI_START_BLOCK_ENV_TEMP_SENSOR_FAULT = 8U,       /* 环境温度传感器故障 */
    UI_START_BLOCK_BOTTLE_H2_PRESSURE_SENSOR_FAULT = 9U, /* 氢瓶压力传感器故障 */
    UI_START_BLOCK_STARTUP_FAILURE_LATCHED = 10U     /* 启动失败锁存 */
} UiStartBlockReason;

/* UI 复位/关机来源枚举：用于解释最近一次退出运行的原因。 */
typedef enum
{
    UI_RESET_REASON_NONE = 0U,              /* 无复位原因 */
    UI_RESET_REASON_CMD_RESET = 1U,         /* 上位机复位命令 */
    UI_RESET_REASON_EMERGENCY_STOP = 2U,    /* 急停 */
    UI_RESET_REASON_PROTECT_SHUTDOWN = 3U,  /* 保护关机 */
    UI_RESET_REASON_STARTUP_FAILURE = 4U    /* 启动失败 */
} UiResetReason;

#define UI_SENSOR_SELF_CHECK_STACK_TEMP_OK          0x0001U /* 电堆温度传感器自检通过 */
#define UI_SENSOR_SELF_CHECK_IN_H2_PRESSURE_OK      0x0002U /* 进氢压力传感器自检通过 */
#define UI_SENSOR_SELF_CHECK_ENV_TEMP_OK            0x0004U /* 环境温度传感器自检通过 */
#define UI_SENSOR_SELF_CHECK_BOTTLE_H2_PRESSURE_OK  0x0008U /* 氢瓶压力传感器自检通过 */

#define UI_START_CONDITION_STACK_VOLTAGE_OK             0x0001U /* 电堆/DCDC 输入电压满足启动 */
#define UI_START_CONDITION_IN_H2_PRESSURE_OK            0x0002U /* 进氢压力满足启动 */
#define UI_START_CONDITION_STACK_TEMP_SENSOR_OK         0x0004U /* 电堆温度传感器有效 */
#define UI_START_CONDITION_IN_H2_PRESSURE_SENSOR_OK     0x0008U /* 进氢压力传感器有效 */
#define UI_START_CONDITION_INTAKE_VALVE_OK              0x0010U /* 进氢阀状态就绪 */
#define UI_START_CONDITION_EXHAUST_VALVE_OK             0x0020U /* 排气阀状态就绪 */
#define UI_START_CONDITION_BLOW_COMPLETE                0x0040U /* 吹扫完成 */
#define UI_START_CONDITION_DCDC_START_ALLOWED           0x0080U /* DCDC 允许启动 */
#define UI_START_CONDITION_ENV_TEMP_SENSOR_OK           0x0100U /* 环境温度传感器有效 */
#define UI_START_CONDITION_BOTTLE_H2_PRESSURE_SENSOR_OK 0x0200U /* 氢瓶压力传感器有效 */

extern uint8_t ui_stack_temp_sensor_ok;          /* UI 字段：电堆温度传感器 0=失败，1=通过 */
extern uint8_t ui_in_h2_pressure_sensor_ok;      /* UI 字段：进氢压力传感器 0=失败，1=通过 */
extern uint8_t ui_env_temp_sensor_ok;            /* UI 字段：环境温度传感器 0=失败，1=通过 */
extern uint8_t ui_bottle_h2_pressure_sensor_ok;  /* UI 字段：氢瓶压力传感器 0=失败，1=通过 */
extern uint8_t ui_blow_complete;                 /* UI 字段：吹扫完成标志 */
extern uint8_t ui_dcdc_input_voltage_ok;         /* UI 字段：DCDC 输入电压满足启动条件 */
extern uint8_t ui_dcdc_start_allowed;            /* UI 字段：DCDC 允许启动 */
extern uint16_t ui_sensor_self_check_bits;       /* UI 字段：传感器自检 bitmask */
extern uint16_t ui_start_condition_bits;         /* UI 字段：启动条件 bitmask */
extern uint16_t ui_start_block_reason;           /* UI 字段：启动阻塞原因枚举 */
extern uint16_t ui_reset_reason;                 /* UI 字段：复位/关机原因枚举 */

extern uint16_t motor_vol, motor_cur;            /* 上位机下发的目标电压和目标电流 */

extern void DCDC_Start(void);                    /* DCDC 启动接口，实现在 DCDC 测试驱动中 */
extern void DCDC_Stop(void);                     /* DCDC 停止接口，实现在 DCDC 测试驱动中 */
extern void DCDC_SoftStop(void);                 /* DCDC 软停止接口，实现在 DCDC 测试驱动中 */

#endif