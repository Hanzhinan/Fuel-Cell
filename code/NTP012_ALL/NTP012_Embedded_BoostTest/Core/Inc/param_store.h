#ifndef PARAM_STORE_H
#define PARAM_STORE_H

/**
 * @file param_store.h
 * @brief 在线标定参数操作接口声明。
 *
 * 本文件只声明参数初始化、读取、写入和排气整表更新接口。
 * 典型调用关系：
 * 1. main.c 上电初始化阶段调用 ParamInitDefault()。
 * 2. Modbus/CAN 后续解析参数写入后调用 ParamSet() 或 ParamSetPurgeTable()。
 * 3. 保护、温控、排气模块通过 ParamGetAll() 读取当前 RAM 参数。
 */

#include <stdint.h>

#include "stm32f4xx_hal.h"
#include "param_data.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 RAM 在线参数为默认值。
 * @param 无。
 * @return 无。
 * @note 当前阶段不读取 Flash；掉电后统一恢复 kParamDefault。
 */
void ParamInitDefault(void);

/**
 * @brief 获取当前 RAM 在线参数。
 * @param 无。
 * @return 当前参数只读指针。
 * @note 调用方只能读取参数，不应通过返回指针修改 gParam。
 */
const ParamData *ParamGetAll(void);

/**
 * @brief 设置一个普通在线参数。
 * @param id 参数 ID，取 ParamId。
 * @param rawValue 参数原始值，单位由 ParamId 决定。
 * @return SUCCESS 表示写入成功，ERROR 表示 ID 或数值非法。
 * @note 本接口只写 RAM 参数，不直接控制 DCDC、阀、风扇或状态机。
 */
ErrorStatus ParamSet(ParamId id, uint16_t rawValue);

/**
 * @brief 预校验一个普通在线参数。
 * @param id 参数 ID，取 ParamId。
 * @param rawValue 参数原始值，单位由 ParamId 决定。
 * @return SUCCESS 表示可以写入，ERROR 表示 ID 或数值非法。
 * @note 本接口只校验不写入，供 Modbus/CAN 在回复 ACK 前判断异常码。
 */
ErrorStatus ParamCanSet(ParamId id, uint16_t rawValue);

/**
 * @brief 读取一个普通在线参数的原始值。
 * @param id 参数 ID，取 ParamId。
 * @return 参数原始值；ID 非法时返回 0。
 * @note 后续 Modbus/CAN 读参数时使用，避免协议层直接访问结构体字段。
 */
uint16_t ParamGetRaw(ParamId id);

/**
 * @brief 整表更新排气 5 档参数。
 * @param table 排气参数表指针，不能为空。
 * @param count 参数档位数量，必须等于 HYDROGEN_CONTROL_PURGE_PARAM_COUNT。
 * @return SUCCESS 表示整表更新成功，ERROR 表示参数非法。
 * @note 校验全部通过后才整体替换，避免半套排气参数进入运行逻辑。
 */
ErrorStatus ParamSetPurgeTable(const HydrogenPurgeParam *table, uint8_t count);

/**
 * @brief 校验排气 5 档参数。
 * @param table 排气参数表指针，不能为空。
 * @param count 参数档位数量，必须等于 HYDROGEN_CONTROL_PURGE_PARAM_COUNT。
 * @return SUCCESS 表示参数合法，ERROR 表示参数非法。
 * @note 本接口只校验不写入，供 485/CAN 整表写入前判断异常码。
 */
ErrorStatus ParamCheckPurgeTable(const HydrogenPurgeParam *table, uint8_t count);

#ifdef __cplusplus
}
#endif

#endif /* PARAM_STORE_H */
