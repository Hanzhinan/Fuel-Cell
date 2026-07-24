#ifndef PARAM_DATA_H
#define PARAM_DATA_H

/**
 * @file param_data.h
 * @brief 在线标定参数数据声明。
 *
 * 本文件只定义参数 ID、参数结构和参数变量声明，不包含参数校验、写入逻辑或硬件控制。
 * 典型调用关系：
 * 1. param_data.c 定义默认参数、当前 RAM 参数和范围表。
 * 2. param_store.c 读取这些数据并实现 ParamInitDefault()、ParamSet() 等操作接口。
 * 3. 保护、温控、排气模块后续只读取 gParam，不直接保存自己的在线参数副本。
 */

#include <stdint.h>

#include "hydrogen_control.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 在线标定参数 ID。
 *
 * ID 顺序用于索引 kParamRange[]，后续 Modbus/CAN 写参数时也统一映射到这些 ID。
 */
typedef enum
{
    PARAM_ID_STACK_UV_WARN_10X = 0U,        /* 电堆欠压报警阈值，单位 0.1V。 */
    PARAM_ID_STACK_UV_PROTECT_10X = 1U,     /* 电堆欠压保护阈值，单位 0.1V。 */
    PARAM_ID_STACK_OV_WARN_10X = 2U,        /* 电堆过压报警阈值，单位 0.1V。 */
    PARAM_ID_STACK_OV_PROTECT_10X = 3U,     /* 电堆过压保护阈值，单位 0.1V。 */
    PARAM_ID_STACK_OC_WARN_10X = 4U,        /* 电堆过流报警阈值，单位 0.1A。 */
    PARAM_ID_STACK_OC_PROTECT_10X = 5U,     /* 电堆过流保护阈值，单位 0.1A。 */
    PARAM_ID_IN_H2_UP_WARN_KPA = 6U,        /* 进氢欠压报警阈值，单位 kPa。 */
    PARAM_ID_IN_H2_UP_PROTECT_KPA = 7U,     /* 进氢欠压保护阈值，单位 kPa。 */
    PARAM_ID_IN_H2_OP_WARN_KPA = 8U,        /* 进氢过压报警阈值，单位 kPa。 */
    PARAM_ID_IN_H2_OP_PROTECT_KPA = 9U,     /* 进氢过压保护阈值，单位 kPa。 */
    PARAM_ID_TARGET_TEMP_10X = 10U,         /* 温控目标温度，单位 0.1degC。 */
    PARAM_ID_BOOT_FAN_DUTY_PCT = 11U,       /* 上电默认风扇占空比，单位 %。 */
    PARAM_ID_SHUT_FAN_OFF_TEMP_10X = 12U,   /* 关机后允许停风扇温度，单位 0.1degC。 */
    PARAM_ID_COUNT = 13U                    /* 在线标定普通参数数量。 */
} ParamId;

/**
 * @brief 在线标定普通参数范围。
 *
 * 范围按 Modbus/CAN 原始整数单位保存，ParamSet() 用它统一拦截非法写入。
 */
typedef struct
{
    uint16_t minRaw; /* 参数允许的最小原始值。 */
    uint16_t maxRaw; /* 参数允许的最大原始值。 */
} ParamRange;

/**
 * @brief 在线标定 RAM 参数。
 *
 * 参数统一保存为通信原始单位，避免 485/CAN/4G 各自做一套倍率转换。
 */
typedef struct
{
    uint16_t stackUvWarn10x;                         /* 电堆欠压报警阈值，单位 0.1V。 */
    uint16_t stackUvProtect10x;                      /* 电堆欠压保护阈值，单位 0.1V。 */
    uint16_t stackOvWarn10x;                         /* 电堆过压报警阈值，单位 0.1V。 */
    uint16_t stackOvProtect10x;                      /* 电堆过压保护阈值，单位 0.1V。 */
    uint16_t stackOcWarn10x;                         /* 电堆过流报警阈值，单位 0.1A。 */
    uint16_t stackOcProtect10x;                      /* 电堆过流保护阈值，单位 0.1A。 */
    uint16_t inH2UpWarnKpa;                          /* 进氢欠压报警阈值，单位 kPa。 */
    uint16_t inH2UpProtectKpa;                       /* 进氢欠压保护阈值，单位 kPa。 */
    uint16_t inH2OpWarnKpa;                          /* 进氢过压报警阈值，单位 kPa。 */
    uint16_t inH2OpProtectKpa;                       /* 进氢过压保护阈值，单位 kPa。 */
    uint16_t targetTemp10x;                          /* 温控目标温度，单位 0.1degC。 */
    uint8_t bootFanDutyPct;                          /* 上电默认风扇占空比，单位 %。 */
    uint16_t shutFanOffTemp10x;                      /* 关机后允许停风扇温度，单位 0.1degC。 */
    HydrogenPurgeParam purge[HYDROGEN_CONTROL_PURGE_PARAM_COUNT]; /* 排气 5 档参数表。 */
} ParamData;

extern ParamData gParam;                              /* 当前 RAM 在线参数，掉电后恢复默认值。 */
extern const ParamData kParamDefault;                 /* 在线参数默认值，必须等于当前固定宏的默认行为。 */
extern const ParamRange kParamRange[PARAM_ID_COUNT];  /* 普通在线参数合法范围表。 */

#ifdef __cplusplus
}
#endif

#endif /* PARAM_DATA_H */
