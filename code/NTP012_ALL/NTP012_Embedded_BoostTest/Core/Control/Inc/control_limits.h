#ifndef CONTROL_LIMITS_H
#define CONTROL_LIMITS_H

/**
 * @file control_limits.h
 * @brief 声明控制命令共用的输入电压、目标电压和输入电流限制接口。
 *
 * 本模块用于统一 Modbus、CAN 和后续 4G 等协议入口的 DCDC 目标参数校验。
 * 协议层在提交 SET_TARGET 命令或写入目标寄存器前调用本文件接口，
 * 保证各通信入口使用同一套安全边界，不再分别维护 485/CAN/4G 私有判断。
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DCDC 允许升压的最小输入电压：单位 0.1V，150 表示 15.0V；按燃料电池文档允许 15V~18V 额定工作区。 */
#define CONTROL_LIMIT_DCDC_INPUT_VOLTAGE_10X_MIN 150U

/* DCDC 允许升压的最大输入电压：单位 0.1V，300 表示 30.0V。 */
#define CONTROL_LIMIT_DCDC_INPUT_VOLTAGE_10X_MAX 300U

/* DCDC 目标输出电压上限：单位 0.1V，540 表示 54.0V。 */
#define CONTROL_LIMIT_TARGET_OUTPUT_VOLTAGE_10X_MAX 540U

/* DCDC 最小升压压差：单位 0.1V，100 表示目标电压至少比输入电压高 10.0V。 */
#define CONTROL_LIMIT_TARGET_OUTPUT_VOLTAGE_MIN_BOOST_10X 100U

/* DCDC 输入电流设定上限：单位 0.1A，140 表示 14.0A。 */
#define CONTROL_LIMIT_INPUT_CURRENT_10X_MAX 140U

/**
 * @brief 控制参数限制检查结果。
 *
 * 协议层可用该结果区分是输入电压不允许、目标电压不允许，还是输入电流不允许，
 * 便于 SWO 或 UI 诊断；Modbus 对外仍统一返回非法数值异常。
 */
typedef enum
{
    CONTROL_LIMIT_RESULT_OK = 0U,                  /* 参数满足当前共用限制。 */
    CONTROL_LIMIT_RESULT_INPUT_VOLTAGE_LOW = 1U,   /* 当前输入电压低于允许升压下限。 */
    CONTROL_LIMIT_RESULT_INPUT_VOLTAGE_HIGH = 2U,  /* 当前输入电压高于允许升压上限。 */
    CONTROL_LIMIT_RESULT_TARGET_VOLTAGE_LOW = 3U,  /* 目标电压未满足输入电压 +10.0V 的最小升压压差。 */
    CONTROL_LIMIT_RESULT_TARGET_VOLTAGE_HIGH = 4U, /* 目标电压超过 54.0V 上限。 */
    CONTROL_LIMIT_RESULT_INPUT_CURRENT_HIGH = 5U   /* 输入电流设定超过 14.0A 上限。 */
} ControlLimitResult;

/**
 * @brief 读取当前 DCDC 输入电压缓存并转换为 0.1V 单位。
 * @param 无。
 * @return 当前 DCDC 输入电压，单位 0.1V。
 * @note 只读取已有 ADC 缓存，不触发重新采样。
 */
uint16_t ControlLimits_GetDcdcInputVoltage10x(void);

/**
 * @brief 检查指定输入电压是否允许 DCDC 升压。
 * @param inputVoltage10x 当前输入电压，单位 0.1V。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示输入电压在 15.0V~30.0V 内。
 * @note 该函数只检查输入电压本身，不检查目标输出电压和输入电流。
 */
ControlLimitResult ControlLimits_CheckDcdcInputVoltage10x(uint16_t inputVoltage10x);

/**
 * @brief 检查指定输入电压和目标输出电压是否满足升压限制。
 * @param inputVoltage10x 当前输入电压，单位 0.1V。
 * @param targetVoltage10x 目标输出电压，单位 0.1V。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示目标电压满足当前输入条件。
 * @note 目标电压必须不超过 54.0V，且至少比输入电压高 10.0V。
 */
ControlLimitResult ControlLimits_CheckDcdcTargetVoltage10x(uint16_t inputVoltage10x,
                                                           uint16_t targetVoltage10x);

/**
 * @brief 检查 DCDC 输入电流设定值是否满足共用限制。
 * @param inputCurrent10x 输入电流设定值，单位 0.1A。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示输入电流不超过 14.0A。
 * @note 这里只检查通信入口设定上限，DCDC 内部仍保留自己的斜率和保护限制。
 */
ControlLimitResult ControlLimits_CheckDcdcInputCurrent10x(uint16_t inputCurrent10x);

/**
 * @brief 按当前采样输入电压检查完整 DCDC 目标参数。
 * @param targetVoltage10x 目标输出电压，单位 0.1V。
 * @param inputCurrent10x 输入电流设定值，单位 0.1A。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示完整目标参数可提交。
 * @note Modbus、CAN 和后续 4G 提交 SET_TARGET 前优先调用该接口。
 */
ControlLimitResult ControlLimits_CheckCurrentDcdcTarget10x(uint16_t targetVoltage10x,
                                                           uint16_t inputCurrent10x);

/**
 * @brief 按指定输入电压检查完整 DCDC 目标参数。
 * @param inputVoltage10x 当前输入电压，单位 0.1V。
 * @param targetVoltage10x 目标输出电压，单位 0.1V。
 * @param inputCurrent10x 输入电流设定值，单位 0.1A。
 * @return 检查结果，CONTROL_LIMIT_RESULT_OK 表示完整目标参数可提交。
 * @note 该接口便于协议层记录检查时使用的输入电压，避免日志再次读取导致数值变化。
 */
ControlLimitResult ControlLimits_CheckDcdcTargetByInput10x(uint16_t inputVoltage10x,
                                                           uint16_t targetVoltage10x,
                                                           uint16_t inputCurrent10x);

#ifdef __cplusplus
}
#endif

#endif /* CONTROL_LIMITS_H */
