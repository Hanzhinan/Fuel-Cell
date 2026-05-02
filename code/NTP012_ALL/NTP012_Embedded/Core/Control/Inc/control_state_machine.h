#ifndef CONTROL_STATE_MACHINE_H
#define CONTROL_STATE_MACHINE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 新状态机内部状态，当前用于镜像旧 SYSTEM_* 状态，后续再逐步替换旧逻辑。 */
typedef enum
{
    kStateSelfTest = 0U,       /* 自检中 */
    kStateStandby = 1U,        /* 待机 */
    kStateStartup = 2U,        /* 启动中 */
    kStateRun = 3U,            /* 运行中 */
    kStateAlarm = 4U,          /* 告警运行 */
    kStateShutdown = 5U,       /* 正常关机或关机完成 */
    kStateFaultShutdown = 6U,  /* 保护停机或启动失败 */
    kStateTest = 7U            /* 测试模式 */
} StateMachineState;

/* 状态机输入，当前保留为 Matlab-friendly 纯模型入口的数据边界。 */
typedef struct
{
    uint8_t startCmd;         /* 启动命令，1 表示请求启动 */
    uint8_t stopCmd;          /* 停机命令，1 表示请求停机 */
    uint8_t resetCmd;         /* 复位命令，1 表示请求清除故障 */
    uint8_t dcdcFaultCode;    /* DCDC 模块故障码，0 表示无故障 */
    uint8_t protectActive;    /* 保护事件标志，1 表示必须停机 */
    uint8_t legacyStatus;     /* 旧 SYSTEM_* 状态值，便于跟跑阶段对照 */
    uint8_t legacyLastStatus; /* 上一次旧 SYSTEM_* 状态值，便于网页侧追踪跳转 */
    uint16_t pileVoltage10x;  /* 电堆输入电压，单位 0.1V */
    uint16_t pileCurrent10x;  /* 电堆输入电流，单位 0.1A */
    uint16_t dcVoltage10x;    /* DCDC 输出电压，单位 0.1V */
    uint16_t dcCurrent10x;    /* DCDC 输出电流，单位 0.1A */
    int16_t pileTempC;        /* 电堆温度，单位 C */
    int16_t dcTempC;          /* DCDC 温度，单位 C */
    uint32_t tickMs;          /* 当前系统毫秒计数 */
} StateMachineInput;

/* 状态机输出，不包含加热膜控制，因为当前硬件不带加热膜。 */
typedef struct
{
    uint8_t h2InletValveOn;   /* 进氢阀镜像状态，1 表示打开 */
    uint8_t purgeValveOn;     /* 排氢阀镜像状态，1 表示打开 */
    uint8_t fanDutyPct;       /* 风扇当前占空比，单位 % */
    uint8_t dcdcEnable;       /* DCDC 运行镜像，1 表示当前处于运行相关状态 */
    uint16_t dcdcTargetV10x;  /* DCDC 目标输出电压，单位 0.1V */
    uint16_t dcdcTargetI10x;  /* DCDC 目标限流值，单位 0.1A */
    uint8_t state;            /* 当前新状态机镜像状态，见 StateMachineState */
    uint8_t lastState;        /* 上一次新状态机镜像状态，见 StateMachineState */
    uint8_t legacyStatus;     /* 当前旧 SYSTEM_* 状态值，便于跟跑对照 */
    uint8_t legacyLastStatus; /* 上一次旧 SYSTEM_* 状态值，便于定位异常跳转 */
} StateMachineOutput;

/* 状态机上下文，保存跨周期状态与计数器。 */
typedef struct
{
    uint8_t state;            /* 当前状态，见 StateMachineState */
    uint8_t lastState;        /* 上一次状态，见 StateMachineState */
    uint8_t legacyStatus;     /* 当前旧 SYSTEM_* 状态值 */
    uint8_t legacyLastStatus; /* 上一次旧 SYSTEM_* 状态值 */
    uint16_t startupCnt10ms;  /* 启动稳定计数，单位 10ms */
    uint16_t shutdownCnt10ms; /* 停机冷却计数，单位 10ms */
    uint32_t stepCount;       /* 10ms 跟跑步数，用于确认主循环是否持续调度 */
} StateMachineContext;

void StateMachineInit(StateMachineContext *context); /* 初始化纯状态机模型上下文 */
void StateMachineModelStep10ms(StateMachineContext *context, const StateMachineInput *input, StateMachineOutput *output); /* 纯模型 10ms 步进入口，不直接触碰硬件 */
void StateMachineRuntimeInit(void); /* 初始化旧状态机跟跑运行态，主循环开始前调用一次 */
void StateMachineStep10ms(void); /* 固定 10ms 跟跑入口，while(1) 中周期调用 */
void StateMachineGetOutput(StateMachineOutput *output); /* 获取最近一次跟跑输出镜像，供调试接口或断点观察 */

#ifdef __cplusplus
}
#endif

#endif /* CONTROL_STATE_MACHINE_H */
