/**
 * @file param_store.c
 * @brief 在线标定参数操作实现。
 *
 * 本文件只负责 RAM 参数初始化、范围校验、单参数读写和排气整表更新。
 * 调用关系：
 * 1. main.c 上电初始化阶段调用 ParamInitDefault()。
 * 2. 后续 Modbus/CAN 参数写入统一调用 ParamSet() 或 ParamSetPurgeTable()。
 * 3. 保护、温控、排气模块通过 ParamGetAll() 读取当前参数。
 *
 * 注意：本文件不操作 DCDC、阀、风扇和状态机，不做 Flash 持久化。
 */

#include "param_store.h"

#include <stddef.h>

/**
 * @brief 判断参数 ID 是否在普通参数范围内。
 * @param id 参数 ID。
 * @return 1U 表示 ID 有效，0U 表示 ID 非法。
 * @note 所有 ParamSet()/ParamGetRaw() 入口先走本函数，避免访问范围表越界。
 */
static uint8_t ParamIsValidId(ParamId id);

/**
 * @brief 判断原始参数值是否在允许范围内。
 * @param id 参数 ID。
 * @param rawValue 参数原始值。
 * @return 1U 表示范围合法，0U 表示范围非法。
 * @note 只检查单参数上下限，跨参数关系由 ParamCheckData() 统一检查。
 */
static uint8_t ParamIsRawInRange(ParamId id, uint16_t rawValue);

/**
 * @brief 把原始值写入参数副本。
 * @param data 参数副本指针，不能为空。
 * @param id 参数 ID。
 * @param rawValue 参数原始值。
 * @return 无。
 * @note 调用前必须已确认 ID 合法；本函数只写副本，避免非法参数直接污染 gParam。
 */
static void ParamWriteRaw(ParamData *data, ParamId id, uint16_t rawValue);

/**
 * @brief 从参数对象读取原始值。
 * @param data 参数对象指针，不能为空。
 * @param id 参数 ID。
 * @return 参数原始值；ID 非法时返回 0。
 * @note 后续 Modbus/CAN 读参数时统一走这里，避免重复写 switch。
 */
static uint16_t ParamReadRaw(const ParamData *data, ParamId id);

/**
 * @brief 检查完整参数对象的一致性。
 * @param data 参数对象指针，不能为空。
 * @return SUCCESS 表示参数整体合法，ERROR 表示存在不一致。
 * @note 用副本做整体检查，避免单个阈值写入后形成保护/报警关系颠倒。
 */
static ErrorStatus ParamCheckData(const ParamData *data);

/**
 * @brief 检查排气参数表合法性。
 * @param table 排气参数表指针，不能为空。
 * @param count 参数档位数量。
 * @return SUCCESS 表示合法，ERROR 表示非法。
 * @note 排气表必须 5 档完整写入，且电流档位递增。
 */
ErrorStatus ParamCheckPurgeTable(const HydrogenPurgeParam *table, uint8_t count);

static uint8_t ParamIsValidId(ParamId id)
{
    return ((uint32_t)id < (uint32_t)PARAM_ID_COUNT) ? 1U : 0U;
}

static uint8_t ParamIsRawInRange(ParamId id, uint16_t rawValue)
{
    if (ParamIsValidId(id) == 0U)
    {
        /* ID 非法时不能访问范围表，直接判非法。 */
        return 0U;
    }

    if ((rawValue < kParamRange[id].minRaw) || (rawValue > kParamRange[id].maxRaw))
    {
        /* 参数超出允许范围时拒绝写入，避免非法阈值进入保护和控制链。 */
        return 0U;
    }

    return 1U;
}

static void ParamWriteRaw(ParamData *data, ParamId id, uint16_t rawValue)
{
    if (data == NULL)
    {
        /* 空指针说明调用路径异常，直接返回避免写非法地址。 */
        return;
    }

    switch (id)
    {
    case PARAM_ID_STACK_UV_WARN_10X:
        data->stackUvWarn10x = rawValue;
        break;
    case PARAM_ID_STACK_UV_PROTECT_10X:
        data->stackUvProtect10x = rawValue;
        break;
    case PARAM_ID_STACK_OV_WARN_10X:
        data->stackOvWarn10x = rawValue;
        break;
    case PARAM_ID_STACK_OV_PROTECT_10X:
        data->stackOvProtect10x = rawValue;
        break;
    case PARAM_ID_STACK_OC_WARN_10X:
        data->stackOcWarn10x = rawValue;
        break;
    case PARAM_ID_STACK_OC_PROTECT_10X:
        data->stackOcProtect10x = rawValue;
        break;
    case PARAM_ID_IN_H2_UP_WARN_KPA:
        data->inH2UpWarnKpa = rawValue;
        break;
    case PARAM_ID_IN_H2_UP_PROTECT_KPA:
        data->inH2UpProtectKpa = rawValue;
        break;
    case PARAM_ID_IN_H2_OP_WARN_KPA:
        data->inH2OpWarnKpa = rawValue;
        break;
    case PARAM_ID_IN_H2_OP_PROTECT_KPA:
        data->inH2OpProtectKpa = rawValue;
        break;
    case PARAM_ID_TARGET_TEMP_10X:
        data->targetTemp10x = rawValue;
        break;
    case PARAM_ID_BOOT_FAN_DUTY_PCT:
        data->bootFanDutyPct = (uint8_t)rawValue;
        break;
    case PARAM_ID_SHUT_FAN_OFF_TEMP_10X:
        data->shutFanOffTemp10x = rawValue;
        break;
    default:
        /* 非法 ID 已在上层拦截，这里保留 default 防御。 */
        break;
    }
}

static uint16_t ParamReadRaw(const ParamData *data, ParamId id)
{
    uint16_t rawValue = 0U;

    if (data == NULL)
    {
        /* 空指针时返回 0，让协议层能安全处理异常读取。 */
        return 0U;
    }

    switch (id)
    {
    case PARAM_ID_STACK_UV_WARN_10X:
        rawValue = data->stackUvWarn10x;
        break;
    case PARAM_ID_STACK_UV_PROTECT_10X:
        rawValue = data->stackUvProtect10x;
        break;
    case PARAM_ID_STACK_OV_WARN_10X:
        rawValue = data->stackOvWarn10x;
        break;
    case PARAM_ID_STACK_OV_PROTECT_10X:
        rawValue = data->stackOvProtect10x;
        break;
    case PARAM_ID_STACK_OC_WARN_10X:
        rawValue = data->stackOcWarn10x;
        break;
    case PARAM_ID_STACK_OC_PROTECT_10X:
        rawValue = data->stackOcProtect10x;
        break;
    case PARAM_ID_IN_H2_UP_WARN_KPA:
        rawValue = data->inH2UpWarnKpa;
        break;
    case PARAM_ID_IN_H2_UP_PROTECT_KPA:
        rawValue = data->inH2UpProtectKpa;
        break;
    case PARAM_ID_IN_H2_OP_WARN_KPA:
        rawValue = data->inH2OpWarnKpa;
        break;
    case PARAM_ID_IN_H2_OP_PROTECT_KPA:
        rawValue = data->inH2OpProtectKpa;
        break;
    case PARAM_ID_TARGET_TEMP_10X:
        rawValue = data->targetTemp10x;
        break;
    case PARAM_ID_BOOT_FAN_DUTY_PCT:
        rawValue = (uint16_t)data->bootFanDutyPct;
        break;
    case PARAM_ID_SHUT_FAN_OFF_TEMP_10X:
        rawValue = data->shutFanOffTemp10x;
        break;
    default:
        rawValue = 0U;
        break;
    }

    return rawValue;
}

static ErrorStatus ParamCheckData(const ParamData *data)
{
    if (data == NULL)
    {
        /* 完整参数为空时不能继续校验，直接拒绝。 */
        return ERROR;
    }

    if (data->stackUvProtect10x > data->stackUvWarn10x)
    {
        /* 欠压保护阈值必须低于或等于欠压报警阈值，避免先保护后报警的语义倒置。 */
        return ERROR;
    }

    if (data->stackOvProtect10x < data->stackOvWarn10x)
    {
        /* 过压保护阈值必须高于或等于过压报警阈值。 */
        return ERROR;
    }

    if (data->stackOcProtect10x < data->stackOcWarn10x)
    {
        /* 过流保护阈值必须高于或等于过流报警阈值。 */
        return ERROR;
    }

    if (data->inH2UpProtectKpa > data->inH2UpWarnKpa)
    {
        /* 进氢欠压保护阈值必须低于或等于报警阈值。 */
        return ERROR;
    }

    if (data->inH2OpProtectKpa < data->inH2OpWarnKpa)
    {
        /* 进氢过压保护阈值必须高于或等于报警阈值。 */
        return ERROR;
    }

    return ParamCheckPurgeTable(data->purge, HYDROGEN_CONTROL_PURGE_PARAM_COUNT);
}

ErrorStatus ParamCheckPurgeTable(const HydrogenPurgeParam *table, uint8_t count)
{
    uint8_t index = 0U;
    uint16_t lastCurrent10x = 0U;

    if ((table == NULL) || (count != HYDROGEN_CONTROL_PURGE_PARAM_COUNT))
    {
        /* 排气参数必须整表写入，避免半套参数进入运行吹扫逻辑。 */
        return ERROR;
    }

    for (index = 0U; index < count; index++)
    {
        if ((table[index].current10x == 0U) ||
            (table[index].intervalSec == 0U) ||
            (table[index].openTime100ms == 0U))
        {
            /* 电流档位、排气周期和开阀时间都不允许为 0，否则会造成节拍异常。 */
            return ERROR;
        }

        if ((index != 0U) && (table[index].current10x <= lastCurrent10x))
        {
            /* 电流档位必须递增，保证运行时按电流选择档位的逻辑可解释。 */
            return ERROR;
        }

        lastCurrent10x = table[index].current10x;
    }

    return SUCCESS;
}

void ParamInitDefault(void)
{
    /* 第一阶段只加载默认 RAM 参数，不读取 Flash，保证掉电后恢复固定默认值。 */
    gParam = kParamDefault;
}

const ParamData *ParamGetAll(void)
{
    return &gParam;
}

ErrorStatus ParamSet(ParamId id, uint16_t rawValue)
{
    ParamData nextParam = gParam;

    if (ParamIsRawInRange(id, rawValue) == 0U)
    {
        /* ID 或单参数范围非法时不修改当前参数，避免通信误写污染运行参数。 */
        return ERROR;
    }

    ParamWriteRaw(&nextParam, id, rawValue);

    if (ParamCheckData(&nextParam) != SUCCESS)
    {
        /* 跨参数关系非法时拒绝整次写入，保证保护阈值关系始终一致。 */
        return ERROR;
    }

    gParam = nextParam;
    return SUCCESS;
}

/**
 * @brief 预校验一个普通在线参数。
 * @param id 参数 ID，取 ParamId。
 * @param rawValue 参数原始值，单位由 ParamId 决定。
 * @return SUCCESS 表示可以写入，ERROR 表示 ID、范围或参数关系非法。
 * @note 本函数只检查副本，不修改 gParam，用于通信层在 ACK 前判断异常码。
 */
ErrorStatus ParamCanSet(ParamId id, uint16_t rawValue)
{
    ParamData nextParam = gParam;

    if (ParamIsRawInRange(id, rawValue) == 0U)
    {
        /* 预校验阶段只判断合法性，不修改当前 RAM 参数。 */
        return ERROR;
    }

    ParamWriteRaw(&nextParam, id, rawValue);

    return ParamCheckData(&nextParam);
}

uint16_t ParamGetRaw(ParamId id)
{
    if (ParamIsValidId(id) == 0U)
    {
        /* 非法 ID 读取返回 0，后续协议层可按地址合法性提前拦截。 */
        return 0U;
    }

    return ParamReadRaw(&gParam, id);
}

ErrorStatus ParamSetPurgeTable(const HydrogenPurgeParam *table, uint8_t count)
{
    uint8_t index = 0U;

    if (ParamCheckPurgeTable(table, count) != SUCCESS)
    {
        /* 整表校验失败时不更新任何一档，避免排气策略半更新。 */
        return ERROR;
    }

    for (index = 0U; index < HYDROGEN_CONTROL_PURGE_PARAM_COUNT; index++)
    {
        gParam.purge[index] = table[index];
    }

    return SUCCESS;
}
