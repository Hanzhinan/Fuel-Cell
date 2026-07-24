/**
 * @file control_limits.c
 * @brief 实现控制命令共用的 DCDC 输入电压、目标电压和输入电流限制。
 *
 * 本文件只做参数范围判断，不执行状态切换、不写 DCDC 目标、不控制阀和风扇。
 * 典型调用顺序：
 * 1. 协议层解析 Modbus/CAN/4G 目标参数。
 * 2. 调用 ControlLimits_CheckCurrentDcdcTarget10x() 或
 *    ControlLimits_CheckDcdcTargetByInput10x() 做统一限制检查。
 * 3. 检查通过后，协议层再走原有 ACK/命令提交/DCDC_SetTargets 路径。
 */

#include "control_limits.h"

#include <stdint.h>

#include "Sys_Config.h"

/**
 * @brief 将浮点物理量安全转换为 uint16_t。
 * @param value 已按目标寄存器单位缩放后的浮点值。
 * @return 小于等于 0 返回 0，大于 uint16_t 上限返回 UINT16_MAX，其余返回截断后的整数。
 * @note 集中处理浮点到 16 位寄存器单位的转换，避免协议层各自做隐式转换。
 */
static uint16_t ControlLimits_ClampFloatToU16(float value)
{
    if (value <= 0.0f)
    {
        return 0U;
    }

    if (value >= (float)UINT16_MAX)
    {
        return UINT16_MAX;
    }

    return (uint16_t)value;
}

/**
 * @brief 读取当前 DCDC 输入电压缓存并转换为 0.1V 单位。
 * @param 无。
 * @return 当前 DCDC 输入电压，单位 0.1V。
 * @note 只读取 DCDC_Voltage_IN 缓存，不触发 ADC 重新采样，避免通信校验干扰控制周期。
 */
uint16_t ControlLimits_GetDcdcInputVoltage10x(void)
{
    return ControlLimits_ClampFloatToU16(DCDC_Voltage_IN * 10.0f);
}

/**
 * @brief 检查指定输入电压是否允许 DCDC 升压。
 * @param inputVoltage10x 当前输入电压，单位 0.1V。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示输入电压在 15.0V~30.0V 内。
 * @note 该限制是通信入口和启动允许共同使用的板级边界。
 */
ControlLimitResult ControlLimits_CheckDcdcInputVoltage10x(uint16_t inputVoltage10x)
{
    if (inputVoltage10x < CONTROL_LIMIT_DCDC_INPUT_VOLTAGE_10X_MIN)
    {
        return CONTROL_LIMIT_RESULT_INPUT_VOLTAGE_LOW;
    }

    if (inputVoltage10x > CONTROL_LIMIT_DCDC_INPUT_VOLTAGE_10X_MAX)
    {
        return CONTROL_LIMIT_RESULT_INPUT_VOLTAGE_HIGH;
    }

    return CONTROL_LIMIT_RESULT_OK;
}

/**
 * @brief 检查指定输入电压和目标输出电压是否满足升压限制。
 * @param inputVoltage10x 当前输入电压，单位 0.1V。
 * @param targetVoltage10x 目标输出电压，单位 0.1V。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示目标电压满足当前输入条件。
 * @note 先检查输入电压，再检查目标电压上限和升压压差，方便诊断定位失败原因。
 */
ControlLimitResult ControlLimits_CheckDcdcTargetVoltage10x(uint16_t inputVoltage10x,
                                                           uint16_t targetVoltage10x)
{
    const uint32_t minTargetVoltage10x =
        (uint32_t)inputVoltage10x + (uint32_t)CONTROL_LIMIT_TARGET_OUTPUT_VOLTAGE_MIN_BOOST_10X;
    ControlLimitResult inputResult = ControlLimits_CheckDcdcInputVoltage10x(inputVoltage10x);

    if (inputResult != CONTROL_LIMIT_RESULT_OK)
    {
        return inputResult;
    }

    if (targetVoltage10x > CONTROL_LIMIT_TARGET_OUTPUT_VOLTAGE_10X_MAX)
    {
        return CONTROL_LIMIT_RESULT_TARGET_VOLTAGE_HIGH;
    }

    if ((uint32_t)targetVoltage10x < minTargetVoltage10x)
    {
        return CONTROL_LIMIT_RESULT_TARGET_VOLTAGE_LOW;
    }

    return CONTROL_LIMIT_RESULT_OK;
}

/**
 * @brief 检查 DCDC 输入电流设定值是否满足共用限制。
 * @param inputCurrent10x 输入电流设定值，单位 0.1A。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示输入电流不超过 14.0A。
 * @note 输入电流下限允许为 0，DCDC 内部会继续做运行下限、斜率和保护处理。
 */
ControlLimitResult ControlLimits_CheckDcdcInputCurrent10x(uint16_t inputCurrent10x)
{
    if (inputCurrent10x > CONTROL_LIMIT_INPUT_CURRENT_10X_MAX)
    {
        return CONTROL_LIMIT_RESULT_INPUT_CURRENT_HIGH;
    }

    return CONTROL_LIMIT_RESULT_OK;
}

/**
 * @brief 按当前采样输入电压检查完整 DCDC 目标参数。
 * @param targetVoltage10x 目标输出电压，单位 0.1V。
 * @param inputCurrent10x 输入电流设定值，单位 0.1A。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示完整目标参数可提交。
 * @note 该接口统一给 Modbus/CAN/4G 使用，避免各协议层复制不同的限制条件。
 */
ControlLimitResult ControlLimits_CheckCurrentDcdcTarget10x(uint16_t targetVoltage10x,
                                                           uint16_t inputCurrent10x)
{
    const uint16_t inputVoltage10x = ControlLimits_GetDcdcInputVoltage10x();
    return ControlLimits_CheckDcdcTargetByInput10x(inputVoltage10x,
                                                  targetVoltage10x,
                                                  inputCurrent10x);
}

/**
 * @brief 按指定输入电压检查完整 DCDC 目标参数。
 * @param inputVoltage10x 当前输入电压，单位 0.1V。
 * @param targetVoltage10x 目标输出电压，单位 0.1V。
 * @param inputCurrent10x 输入电流设定值，单位 0.1A。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示完整目标参数可提交。
 * @note 先检查电压链路，再检查电流设定，保证返回原因优先反映是否允许升压。
 */
ControlLimitResult ControlLimits_CheckDcdcTargetByInput10x(uint16_t inputVoltage10x,
                                                           uint16_t targetVoltage10x,
                                                           uint16_t inputCurrent10x)
{
    ControlLimitResult result = ControlLimits_CheckDcdcTargetVoltage10x(inputVoltage10x,
                                                                        targetVoltage10x);

    if (result != CONTROL_LIMIT_RESULT_OK)
    {
        return result;
    }

    return ControlLimits_CheckDcdcInputCurrent10x(inputCurrent10x);
}
