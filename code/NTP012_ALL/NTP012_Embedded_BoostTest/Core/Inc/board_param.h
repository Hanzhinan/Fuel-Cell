#ifndef BOARD_PARAM_H
#define BOARD_PARAM_H

/**
 * @file board_param.h
 * @brief 板级硬件装配配置声明。
 *
 * 本文件只描述当前板子实际安装了哪些传感器和执行器，不保存保护阈值、
 * 在线标定参数或运行状态。后续保护、自检和 UI 诊断可以读取本配置，
 * 用来区分“硬件未安装”和“硬件安装但故障”。
 */

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 板级硬件装配配置。
 *
 * 每个字段只表示对应硬件是否真实安装；不要在这里表达阈值、状态或命令。
 */
typedef struct
{
    bool hasStackTempSensor;     /* 电堆温度传感器是否安装。 */
    bool hasInH2PressureSensor;  /* 进氢压力传感器是否安装。 */
    bool hasInValve;             /* 进氢阀是否安装。 */
    bool hasPurgeValve;          /* 排气阀是否安装。 */
    bool hasFanPwm;              /* 风扇 PWM 控制是否安装。 */
    bool hasDcdc;                /* DCDC 升压模块是否安装。 */
} BoardParam;

/**
 * @brief 获取当前板级硬件装配配置。
 * @param 无。
 * @return 当前板级硬件装配配置指针；返回值指向只读静态配置，不允许调用方修改。
 * @note 第一版只提供读取入口，不直接改变保护逻辑，避免影响当前可运行版本。
 */
const BoardParam *BoardParamGet(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_PARAM_H */
