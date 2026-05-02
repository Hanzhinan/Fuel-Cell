#ifndef TEMPERATURE_CONTROL_H
#define TEMPERATURE_CONTROL_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

/* 温控模块头文件。
 * 本文件定义温控运行态结构体，以及对外提供的初始化/步进接口。
 * 典型调用顺序为：
 * 1. 系统进入启动阶段时调用 TemperatureControlInit() 清空历史状态。
 * 2. 系统运行阶段按原节拍调用 TemperatureControlStep() 执行一次温控。
 * 3. 温控内部仍直接下发风扇 PWM，sys_ctrl.c 只负责提供当前温度输入。
 */

/* 温控运行态结构体，仅保存跨周期需要保留的状态量。 */
typedef struct
{
    float setTempC;      /* 当前目标温度，单位摄氏度 */
    float actualTempC;   /* 当前实测温度，单位摄氏度 */
    float errorC;        /* 当前温差，单位摄氏度 */
    float lastErrorC;    /* 上一周期温差，单位摄氏度 */
    float integralValue; /* PID 积分累计值，用于消除稳态误差 */
    uint32_t lastTickMs; /* 上一周期执行时间戳，单位毫秒 */
    uint8_t dutyPct;     /* 最近一次输出的风扇占空比，单位百分比 */
} TemperatureControlState;

/* 初始化温控运行态，恢复到旧版 temp_pid_Init() 的初始状态。 */
void TemperatureControlInit(TemperatureControlState *state);

/* 执行一次温控步进，恢复到旧版 temp_control() 的控制行为。 */
uint8_t TemperatureControlStep(TemperatureControlState *state, float currentTempC);

#ifdef __cplusplus
}
#endif

#endif /* TEMPERATURE_CONTROL_H */
