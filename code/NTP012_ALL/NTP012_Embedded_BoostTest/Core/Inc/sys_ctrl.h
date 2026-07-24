#ifndef __SYS_CTRL_H
#define __SYS_CTRL_H

#include <stdbool.h>
#include "stm32f4xx_hal.h"

#define SendTime_s 1      /* 数据发送周期，单位 s */
#define blowNum 3         /* 启动吹扫次数 */

#define PileNum 1         /* 电堆数量 */

#define DCDC_POWER_SUPPLY_TEST_ENABLE 1U              /* 升压测试板模式：1=跳过电堆/氢气/传感器流程，485 开机后只按 DCDC 输入边界启动升压 */

#define SYS_START_CMD_NONE 0U                         /* 旧 System_Start 命令：无待处理命令 */
#define SYS_START_CMD_POWER_ON 1U                     /* 旧 System_Start 命令：请求开机 */
#define SYS_START_CMD_STOP_REQUEST 2U                 /* 旧 System_Start 命令：请求停止运行 */
#define SYS_START_CMD_SOFT_SHUTDOWN 3U                /* 旧 System_Start 命令：进入关机流程后请求 DCDC 软停机 */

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
    SYSTEM_SHUTTING_DOWN = 4,       /* 关机过渡：正常关机和保护停机共用执行动作，最终出口由内部关机原因决定 */
    SYSTEM_SHUTDOWN = 5,            /* 正常关机完成：不保留保护故障语义，延时后可回到待机 */
    SYSTEM_PROTECT_SHUTDOWN = 11,   /* 保护停机完成：保留故障码、保护来源和复位原因，等待人工确认或复位 */
    SYSTEM_ALARM = 15,              /* 运行中一级报警：输出仍按运行态处理，恢复后回运行，升级后进保护停机 */
    SYSTEM_STARTUP_FAILURE = 17     /* 启动失败锁存：自检或启动条件失败，禁止条件恢复后自动发电，必须人工重试 */
} System_Status;

/* 系统故障位定义：只保留当前保护链仍会写入的氢系统温度/电压故障。 */
typedef enum
{
    Hy_OverTemp = 0x08,             /* 氢系统过温 */
    Hy_UnderVol = 0x10              /* 氢系统欠压 */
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
void SystemBootSelfTest(void);                     /* 上电初始化完成后进入自检状态，避免 main.c 直接改主状态 */

float PressureSamp(uint8_t channel);               /* 压力采样换算 */
void System_StatusSW(void);                        /* 主系统状态机 */
bool SysAccOn(void);                               /* 读取 ACC 点火输入消抖后的稳定状态，true=ACC 打开 */

extern BAT_realtimeInfo_TypeDef BAT_realtimeInfo;  /* 实时信息全局缓存 */
extern BAT_baseInfo_TypeDef BAT_baseInfo;          /* 设备基础信息全局缓存 */
extern IO_TypeDef GEN_CMD;                         /* 通用 IO 命令控制字 */
extern uint16_t HyCylinderCapacity;                /* 氢瓶容量参数 */
extern uint8_t HyControl;                          /* 氢系统控制标志 */
extern uint8_t DC_Mode;                            /* DCDC 工作模式 */

extern uint8_t sys_error;                          /* 系统错误标志 */

extern System_ParaTypeDef System_ParaStructure;    /* 系统参数全局缓存 */
extern float inH2Pressure, H2Pressure;             /* 进氢压力、氢瓶压力兼容字段 */
extern float inH2PressureVolt;                     /* 进氢压力传感器电压缓存，单位 V */
extern int16_t DC_Temperature, Pile_Temperature;   /* DCDC 温度、电堆温度 */
extern float PileTempC;                            /* 电堆温度小数缓存，单位 degC，供温控平滑计算使用 */
extern uint8_t FanDuty;                            /* 风扇占空比 */

extern float DcDcStartVoltage;                     /* DCDC 启动电压阈值 */
extern float TargetVoltage;                        /* DCDC 目标电压 */
extern float TargetCurrent;                        /* DCDC 输入电流目标 */
extern uint8_t System_Start;                       /* 系统启停命令状态 */
extern int16_t DcTempTHMax[2], PileTempTHMax[2], PileTempTHMin, EvnTempTHMax[2], EvnTempTHMin; /* 温度保护阈值，数组 0=预警，1=保护 */
extern uint8_t H2ContentTHMax[2];                  /* 氢浓度兼容阈值，当前硬件固定为 0 */
extern float PileCurrTHMax[2], PileVoltTHMax[2], PileVoltTHMin[2], H2PressureTHMin[2]; /* 电堆和氢瓶兼容阈值，数组 0=预警，1=保护 */
extern float InH2PressureTHMax[2], InH2PressureTHMin[2], LoadVoltTHMax[2], LoadVoltTHMin[2], LoadCurrTHMax[2]; /* 进氢与负载保护阈值，数组 0=预警，1=保护 */
extern uint8_t EvnTempProtSW, H2ConceProtSW, InH2PressProtSW, H2BotPrseeProtSW; /* 保护功能开关；无效硬件项固定清零 */

/* UI 启动阻塞原因枚举：让前端不用根据多个模拟量猜原因。 */
typedef enum
{
    UI_START_BLOCK_NONE = 0U,                        /* 无阻塞 */
    UI_START_BLOCK_STACK_VOLTAGE_LOW = 1U,           /* 电堆/DCDC 输入电压低 */
    UI_START_BLOCK_IN_H2_PRESSURE_LOW = 2U,          /* 进氢压力低 */
    UI_START_BLOCK_STACK_TEMP_SENSOR_FAULT = 3U,     /* 电堆温度传感器故障 */
    UI_START_BLOCK_IN_H2_PRESSURE_SENSOR_FAULT = 4U, /* 进氢压力传感器故障 */
    UI_START_BLOCK_BLOW_NOT_COMPLETE = 6U,           /* 吹扫未完成 */
    UI_START_BLOCK_DCDC_NOT_ALLOWED = 7U,            /* DCDC 不允许启动 */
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

/* UI 传感器自检位图：与 Modbus 1bit 传输位保持一致。 */
typedef union
{
    uint16_t all; /* 传感器自检原始 bitmask */
    struct
    {
        unsigned short stack_temp_ok : 1;         /* bit0：电堆温度传感器 */
        unsigned short in_h2_pressure_ok : 1;     /* bit1：进氢压力传感器 */
        unsigned short reserved : 14;             /* bit2~15：预留 */
    } bit;
} UiSensorSelfCheckBits;

#define UI_START_CONDITION_STACK_VOLTAGE_OK             0x0001U /* 电堆/DCDC 输入电压满足启动 */
#define UI_START_CONDITION_IN_H2_PRESSURE_OK            0x0002U /* 进氢压力满足启动 */
#define UI_START_CONDITION_STACK_TEMP_SENSOR_OK         0x0004U /* 电堆温度传感器有效 */
#define UI_START_CONDITION_IN_H2_PRESSURE_SENSOR_OK     0x0008U /* 进氢压力传感器有效 */
#define UI_START_CONDITION_BLOW_COMPLETE                0x0040U /* 吹扫完成 */
#define UI_START_CONDITION_DCDC_START_ALLOWED           0x0080U /* DCDC 允许启动 */

extern UiSensorSelfCheckBits ui_sensor_self_check; /* UI 字段：传感器自检 bitmask */
extern uint8_t ui_blow_complete;                 /* UI 字段：吹扫完成标志 */
extern uint8_t ui_dcdc_input_voltage_ok;         /* UI 字段：DCDC 输入电压满足启动条件 */
extern uint8_t ui_dcdc_start_allowed;            /* UI 字段：DCDC 允许启动 */
extern uint16_t ui_start_condition_bits;         /* UI 字段：启动条件 bitmask */
extern uint16_t ui_start_block_reason;           /* UI 字段：启动阻塞原因枚举 */
extern uint16_t ui_reset_reason;                 /* UI 字段：复位/关机原因枚举 */

#endif
