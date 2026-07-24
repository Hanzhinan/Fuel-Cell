#ifndef HYDROGEN_CONTROL_H
#define HYDROGEN_CONTROL_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

#include "stm32f4xx_hal.h"

/* 氢控/吹扫模块头文件。
 * 本文件定义氢控运行态结构体、运行吹扫参数结构体，以及对外提供的参数设置、
 * 初始化、启动吹扫、运行吹扫、停机吹扫和排氢阀统计接口。
 * 典型调用顺序为：
 * 1. 系统初始化阶段可先调用 HydrogenControlSetPurgeParams() 设置当前电堆的吹扫参数。
 * 2. 系统初始化阶段调用 HydrogenControlInit()，清空各吹扫子流程的历史状态。
 * 3. 启动阶段周期调用 HydrogenControlStartBlow()，直到返回 SUCCESS。
 * 4. 运行/告警阶段周期调用 HydrogenControlProcess()。
 * 5. 停机阶段周期调用 HydrogenControlShutBlow()。
 * 6. UI/诊断读取 HydrogenControlGetPurgeCount() 和 HydrogenControlGetPurgeOpenMs()
 *    获取排氢阀开启次数和累计开启时间。
 */

#define HYDROGEN_CONTROL_PURGE_PARAM_COUNT 5U /* 运行吹扫参数档位数量，当前保留旧策略的 5 档电流分段。 */

/* 运行吹扫参数结构体，用于按 DCDC 输入电流选择排气阀开关周期。 */
typedef struct
{
    uint16_t current10x;   /* 本档上限电流，单位 0.1A；最后一档超出上限时仍使用最后一组参数。 */
    uint8_t intervalSec;   /* 排气阀关闭间隔，单位秒；用于控制多久排气一次。 */
    uint8_t openTime100ms; /* 排气阀打开时间，单位 100ms；例如 5 表示打开 0.5s。 */
} HydrogenPurgeParam;

/* 氢控运行态结构体，仅保存跨周期需要保留的阀门状态和定时信息。 */
typedef struct
{
    uint8_t valveState; /* 当前吹扫阀输出状态，0 表示关闭，1 表示打开 */

    uint32_t processLastSwitchTickMs; /* 正常吹扫上一次切换时间戳，单位毫秒 */
    uint8_t processFirstRun;          /* 正常吹扫是否首次执行，1 表示是 */

    uint32_t startupLastSwitchTickMs; /* 启动吹扫上一次切换时间戳，单位毫秒 */
    uint8_t startupFirstRun;          /* 启动吹扫是否首次执行，1 表示是 */
    uint8_t startupToggleCount;       /* 启动吹扫已经完成的阀门翻转次数 */

    uint32_t shutdownLastSwitchTickMs; /* 停机吹扫上一次切换时间戳，单位毫秒 */
    uint8_t shutdownFirstRun;          /* 停机吹扫是否首次执行，1 表示是 */
} HydrogenControlState;

/* 设置运行吹扫参数，调用方应在启动氢控流程前设置，避免运行中突然改变排气节拍。 */
ErrorStatus HydrogenControlSetPurgeParams(const HydrogenPurgeParam *params, uint8_t count);

/* 初始化氢控运行态，恢复旧版静态局部变量的初始状态。 */
void HydrogenControlInit(HydrogenControlState *state);

/* 执行一次启动吹扫，恢复旧版 startBlow() 的控制行为。 */
ErrorStatus HydrogenControlStartBlow(HydrogenControlState *state);

/* 执行一次运行阶段吹扫调度，恢复旧版 gpio_control_process() 的控制行为。 */
void HydrogenControlProcess(HydrogenControlState *state);

/* 执行一次停机吹扫调度，恢复旧版 shutBlow() 的控制行为。 */
void HydrogenControlShutBlow(HydrogenControlState *state);

/* 设置排氢阀命令输出，并统计从关闭到打开的次数和累计打开时间。 */
void HydrogenControlSetPurgeOutput(uint8_t enable);

/* 复位排氢阀统计值，保留当前排氢阀命令输出状态不变。 */
void HydrogenControlResetPurgeStats(void);

/* 获取排氢阀从关闭到打开的累计次数，返回值单位为次。 */
uint32_t HydrogenControlGetPurgeCount(void);

/* 获取排氢阀累计打开时间，返回值单位为 ms。 */
uint32_t HydrogenControlGetPurgeOpenMs(void);

#ifdef __cplusplus
}
#endif

#endif /* HYDROGEN_CONTROL_H */
