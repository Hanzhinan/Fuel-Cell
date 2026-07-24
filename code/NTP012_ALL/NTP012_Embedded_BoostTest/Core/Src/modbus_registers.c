/**
 * @file modbus_registers.c
 * @brief 实现 Modbus 寄存器表、保持寄存器写入校验、UI 输入寄存器映射和注入缓存。
 *
 * 本文件对外提供 ModbusRegisters_Init()、ModbusRegisters_GetHoldingValue()、
 * ModbusRegisters_SetHoldingValue()、ModbusRegisters_CommitDcdcTargetsIfTouched()、
 * ModbusRegisters_GetUiValue() 和
 * update_system_data() 等入口。ModbusRTU_handle.c 负责 RTU 帧、CRC 和功能码分发，
 * 收到读写请求后调用本文件接口完成寄存器访问；0x10 整帧写完后再提交 DCDC 目标，
 * 避免同一帧电压和电流分两次提交；main.c 和 DCDC 调试路径继续通过 update_system_data()
 * 刷新实时测量缓存。
 */

#include "modbus_registers.h"

#include <string.h>

#include "DCDC_TEST_Driver.h"
#include "System_Data.h"
#include "Sys_Config.h"
#include "control_command.h"
#include "control_limits.h"
#include "dcConfig.h"
#include "gpio.h"
#include "hydrogen_control.h"
#include "param_store.h"
#include "stm32f4xx_hal.h"
#include "sys_ctrl.h"
#include "swo_log.h"
#include "temperature_control.h"
#include "tim.h"

/* UI/CSV 电堆电流显示滤波系数：只用于上传显示，DCDC 控制和保护仍使用原始 DCDC_Current_IN。 */
#define MODBUS_STACK_CURRENT_DISPLAY_FILTER_ALPHA 0.12f

/* UI/CSV 电堆电流显示滤波周期：限制滤波更新频率，避免主循环过快时显示值仍跟着 ADC 噪声抖动。 */
#define MODBUS_STACK_CURRENT_DISPLAY_FILTER_PERIOD_MS 200U

/* UI/CSV 电堆电流诊断打印周期：与 DCDC 快照保持 500ms 量级，便于对齐 SWO 日志且避免刷屏。 */
#define MODBUS_STACK_CURRENT_DEBUG_LOG_PERIOD_MS 500U

/* 32 位诊断量拆成 Modbus 高低 16 位时使用的低位掩码。 */
#define MODBUS_U32_LOW_MASK 0xFFFFU

/* 32 位诊断量拆成 Modbus 高低 16 位时使用的高位右移位数。 */
#define MODBUS_U32_HIGH_SHIFT 16U

/* Modbus 寄存器实时缓存：写保持寄存器和刷新 UI 输入寄存器时共同维护。 */
SystemData sys_data;

/* DCDC 调试控制标志：保留旧 main.c 外部引用，后续清理调试入口时再收口。 */
uint8_t DCDC_Test_Contrl_Flag = 0U;

/* UI 注入开关：用于前端调试时冻结输入寄存器为人工写入值。 */
static uint16_t gUiInjectEnable = 0U;

/* UI 注入缓存：镜像输入寄存器 0x0001~0x002F，不覆盖版本号。 */
static uint16_t gUiInjectRegisters[REG_UI_INJECT_REGISTER_COUNT] = {0U};

/* UI 注入脏标志：避免重复同步覆盖上位机刚写入的注入值。 */
static uint8_t gUiInjectDirty = 0U;

/* 上一次已提交给 DCDC 的目标电压原始值，单位 0.1V，用于避免重复提交相同目标。 */
static uint16_t gLastCommittedDcdcTargetVoltage10x = 0U;

/* 上一次已提交给 DCDC 的输入限流原始值，单位 0.1A，用于避免重复提交相同目标。 */
static uint16_t gLastCommittedDcdcInputCurrent10x = 0U;

/* DCDC 目标是否已经提交过；首次写入目标寄存器时必须提交一次。 */
static uint8_t gDcdcTargetCommitted = 0U;

/* UI/CSV 电堆电流显示滤波值，单位 A；只解决显示曲线抖动，不参与控制和保护。 */
static float gStackCurrentDisplayFiltered = 0.0f;

/* UI/CSV 电堆电流显示滤波器是否已初始化；运行首帧直接取原始值，避免从 0A 慢慢爬升。 */
static uint8_t gStackCurrentDisplayFilterReady = 0U;

/* UI/CSV 电堆电流显示滤波上次更新时间，单位 ms；用于让滤波强度不受主循环频率影响。 */
static uint32_t gStackCurrentDisplayFilterLastMs = 0U;

#if (SWO_LOG_DCDC_SNAPSHOT_ENABLE != 0U)
/* UI/CSV 电堆电流 SWO 诊断上次打印时间，单位 ms；只影响日志节流，不参与控制。 */
static uint32_t gStackCurrentDebugLogLastMs = 0U;
#endif

/**
 * @brief 判断寄存器地址是否为普通在线参数。
 * @param regAddr 保持寄存器地址。
 * @return 1U 表示普通在线参数地址，0U 表示不是。
 * @note 普通在线参数按 ParamId 顺序从 REG_PARAM_START 开始排列。
 */
static uint8_t ModbusRegisters_IsParamReg(uint16_t regAddr)
{
    return ((regAddr >= REG_PARAM_START) && (regAddr <= REG_PARAM_END)) ? 1U : 0U;
}

/**
 * @brief 判断寄存器地址是否为排气整表参数。
 * @param regAddr 保持寄存器地址。
 * @return 1U 表示排气参数地址，0U 表示不是。
 * @note 排气参数独立放在 REG_PARAM_PURGE_START，避免和普通参数连续写混在一起。
 */
static uint8_t ModbusRegisters_IsPurgeReg(uint16_t regAddr)
{
    return ((regAddr >= REG_PARAM_PURGE_START) && (regAddr <= REG_PARAM_PURGE_END)) ? 1U : 0U;
}

/**
 * @brief 把普通在线参数寄存器地址转换为 ParamId。
 * @param regAddr 保持寄存器地址。
 * @return 对应 ParamId；调用前必须确认地址合法。
 * @note 地址和 ParamId 一一对应，避免协议层直接访问 ParamData 成员。
 */
static ParamId ModbusRegisters_GetParamId(uint16_t regAddr)
{
    return (ParamId)(regAddr - REG_PARAM_START);
}

/**
 * @brief 从 15 个寄存器值构造排气参数表。
 * @param regValues 15 个寄存器原始值，不能为空。
 * @param table 输出排气参数表，不能为空。
 * @return 无。
 * @note 调用前已确认每个原始值都能放入 uint8_t，这里只做结构化拷贝。
 */
static void ModbusRegisters_BuildPurgeTable(const uint16_t *regValues, HydrogenPurgeParam *table)
{
    uint8_t index = 0U;

    if ((regValues == NULL) || (table == NULL))
    {
        /* 指针异常时不能构造参数表，直接返回避免非法访问。 */
        return;
    }

    for (index = 0U; index < HYDROGEN_CONTROL_PURGE_PARAM_COUNT; index++)
    {
        uint16_t offset = (uint16_t)((uint16_t)index * REG_PARAM_PURGE_REGS_PER_BAND);

        table[index].current10x = regValues[offset];
        table[index].intervalSec = (uint8_t)regValues[offset + 1U];
        table[index].openTime100ms = (uint8_t)regValues[offset + 2U];
    }
}

/**
 * @brief 把 Modbus 系统命令映射为统一控制命令类型。
 * @param cmd Modbus 控制寄存器写入的系统命令。
 * @return 对应的统一控制命令类型；未知命令返回 CONTROL_COMMAND_TYPE_NONE。
 * @note 校验层已经过滤非法值，本函数保留 default 只是防御后续误调用。
 */
static ControlCommandType ModbusRegisters_MapSystemCommand(SystemCommand cmd)
{
    switch (cmd)
    {
    case CMD_POWERON:
        return CONTROL_COMMAND_TYPE_START;

    case CMD_SHUTDOWN:
        return CONTROL_COMMAND_TYPE_STOP;

    case CMD_RESET:
        return CONTROL_COMMAND_TYPE_RESET;

    case CMD_EMERGENCY_STOP:
        return CONTROL_COMMAND_TYPE_ESTOP;

    default:
        return CONTROL_COMMAND_TYPE_NONE;
    }
}

/**
 * @brief 提交一条 Modbus 来源的统一命令。
 * @param command 待提交命令。
 * @return 无。
 * @note 提交结果不影响现有 Modbus ACK/异常响应；动作命令由状态机统一消费。
 */
static void ModbusRegisters_SubmitCommand(ControlCommand *command)
{
    if (command == (ControlCommand *)0)
    {
        return;
    }

    command->source = CONTROL_COMMAND_SOURCE_MODBUS;
    command->timestampMs = HAL_GetTick();
    (void)ControlCommand_Submit(command);
}

/**
 * @brief 提交系统控制命令。
 * @param cmd Modbus 系统控制命令。
 * @return 无。
 * @note 协议层只提交统一命令，不直接改状态机状态。
 */
static void ModbusRegisters_SubmitSystemCommand(SystemCommand cmd)
{
    ControlCommand command;

    (void)memset(&command, 0, sizeof(command));
    command.type = ModbusRegisters_MapSystemCommand(cmd);
    if (command.type == CONTROL_COMMAND_TYPE_NONE)
    {
        return;
    }

    ModbusRegisters_SubmitCommand(&command);
}

/**
 * @brief 提交 DCDC 目标参数命令。
 * @param voltage10x 目标输出电压，单位 0.1V。
 * @param current10x 输入电流限制，单位 0.1A。
 * @return 无。
 * @note 只在整帧目标值提交后调用，避免电压/电流出现半更新；当前仍只进入参数缓存。
 */
static void ModbusRegisters_SubmitTargetCommand(uint16_t voltage10x,
                                                uint16_t current10x)
{
    ControlCommand command;

    (void)memset(&command, 0, sizeof(command));
    command.type = CONTROL_COMMAND_TYPE_SET_TARGET;
    command.targetVoltage10x = voltage10x;
    command.inputCurrent10x = current10x;
    ModbusRegisters_SubmitCommand(&command);
}

/**
 * @brief 提交风扇调试参数命令。
 * @param fanDutyPercent 风扇占空比，单位百分比。
 * @return 无。
 * @note 当前仍由原寄存器路径直接控制 PWM，本函数只记录统一命令参数缓存。
 */
static void ModbusRegisters_SubmitFanCommand(uint16_t fanDutyPercent)
{
    ControlCommand command;

    (void)memset(&command, 0, sizeof(command));
    command.type = CONTROL_COMMAND_TYPE_SET_FAN;
    command.fanDutyPercent = fanDutyPercent;
    ModbusRegisters_SubmitCommand(&command);
}

/**
 * @brief 执行 Modbus 风扇调试占空比输出。
 * @param dutyPct 风扇占空比，单位百分比。
 * @return 无。
 * @note 频率由 TIM1 初始化固定为 25kHz，这里只使用 HAL 官方接口启动、停止和改 CCR。
 */
static void ModbusSetFanDuty(uint16_t dutyPct)
{
    /* Modbus 只接收逻辑占空比，具体 PWM 输出由温控模块统一处理。 */
    TempCtrlSetFanDuty(dutyPct);
}

/**
 * @brief 提交阀调试参数命令。
 * @param valveMask 有效阀位掩码。
 * @param valveOn 阀命令，0=关，非 0=开。
 * @return 无。
 * @note 阀没有反馈，统一命令层也只缓存命令输出，不推断真实阀状态。
 */
static void ModbusRegisters_SubmitValveCommand(uint16_t valveMask,
                                               uint16_t valveOn)
{
    ControlCommand command;

    (void)memset(&command, 0, sizeof(command));
    command.type = CONTROL_COMMAND_TYPE_SET_VALVE;
    command.valveMask = valveMask;
    if ((valveMask & (uint16_t)CONTROL_COMMAND_VALVE_MASK_INLET) != 0U)
    {
        command.inletValveOn = valveOn;
    }
    if ((valveMask & (uint16_t)CONTROL_COMMAND_VALVE_MASK_PURGE) != 0U)
    {
        command.purgeValveOn = valveOn;
    }

    ModbusRegisters_SubmitCommand(&command);
}

/**
 * @brief 将浮点测量值安全转换为 uint16_t。
 * @param value 待转换的物理量，调用方已按寄存器单位完成缩放。
 * @return 小于等于 0 返回 0，大于 uint16_t 上限返回 UINT16_MAX，其余显式转换。
 * @note UI 寄存器是 16 位无符号值，集中钳位可避免隐式浮点到整数转换溢出。
 */
static uint16_t ModbusRegisters_ClampFloatToU16(float value)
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
 * @brief 提交系统控制命令。
 * @param cmd 上位机写入的控制命令。
 * @return 无。
 * @note 保留函数名兼容原调用点；实际只提交统一命令，避免 Modbus 层直接改状态。
 */
static void ModbusRegisters_ExecuteSystemCommand(SystemCommand cmd)
{
    ModbusRegisters_SubmitSystemCommand(cmd);
}

/**
 * @brief 将状态机阀命令输出打包为 UI bitmask。
 * @param stateOutput 状态机输出快照。
 * @return bit0 表示进氢阀命令，bit1 表示排气阀命令。
 * @note 阀没有真实反馈，UI 只能显示命令输出状态。
 */
static uint16_t ModbusRegisters_GetValveStatusBits(const StateMachineOutput *stateOutput)
{
    uint16_t value = 0U;

    if (stateOutput == NULL)
    {
        return 0U;
    }

    if (stateOutput->h2InletValveOn != 0U)
    {
        value |= 0x0001U;
    }

    if (stateOutput->purgeValveOn != 0U)
    {
        value |= 0x0002U;
    }

    return value;
}

/**
 * @brief 读取 MCU UID 的高 16 位。
 * @param 无。
 * @return UID word0 的高 16 位。
 * @note 该字段只用于 UI 显示设备标识，不参与控制逻辑。
 */
static uint16_t ModbusRegisters_GetDeviceIdHigh(void)
{
    const uint32_t uidWord0 = HAL_GetUIDw0();
    return (uint16_t)((uidWord0 >> 16U) & 0xFFFFU);
}

/**
 * @brief 读取 MCU UID 的低 16 位。
 * @param 无。
 * @return UID word0 的低 16 位。
 * @note 与高 16 位组合后供 UI 显示设备标识。
 */
static uint16_t ModbusRegisters_GetDeviceIdLow(void)
{
    const uint32_t uidWord0 = HAL_GetUIDw0();
    return (uint16_t)(uidWord0 & 0xFFFFU);
}

/**
 * @brief 根据编译宏导出硬件版本。
 * @param 无。
 * @return 高字节主版本、低字节次版本；未知硬件返回 0。
 * @note 未识别硬件时返回 0，避免 UI 显示伪造版本。
 */
static uint16_t ModbusRegisters_GetHardwareVersion(void)
{
#if defined(NT20AUI_V2_1)
    return 0x0201U;
#elif defined(NT20AUI_V2_0)
    return 0x0200U;
#elif defined(NT30AUDI_V2_1)
    return 0x0201U;
#elif defined(NT30AUDI_V2_0)
    return 0x0200U;
#elif defined(NT30AUDI_V1_0)
    return 0x0100U;
#else
    return 0x0000U;
#endif
}

/**
 * @brief 从 FCU_VER 中解析 4 位十进制版本片段。
 * @param startIndex 起始字符下标，通常为 0 或 4。
 * @return 解析出的 0~9999 数值；遇到非数字提前停止。
 * @note 保持旧软件版本显示格式，不在这里解释日期语义。
 */
static uint16_t ModbusRegisters_ParseSoftwareVersionPart(uint8_t startIndex)
{
    uint16_t value = 0U;
    uint8_t index = 0U;

    while (index < 4U)
    {
        const char versionChar = FCU_VER[startIndex + index];

        if ((versionChar < '0') || (versionChar > '9'))
        {
            break;
        }

        value = (uint16_t)((value * 10U) + (uint16_t)(versionChar - '0'));
        index++;
    }

    return value;
}

/**
 * @brief 初始化 Modbus 寄存器缓存和 UI 注入缓存。
 * @param 无。
 * @return 无。
 * @note 由 ModbusRTU_Simple_Init() 在从站地址设置后调用一次。
 */
void ModbusRegisters_Init(void)
{
    gUiInjectEnable = 0U;
    gUiInjectDirty = 0U;
    (void)memset(gUiInjectRegisters, 0, sizeof(gUiInjectRegisters));

    (void)memset(&sys_data, 0, sizeof(SystemData));
    sys_data.system_status = STATUS_INIT;
    sys_data.fault_level = FAULT_NONE;
    sys_data.system_control = 0U;
    sys_data.target_output_voltage_10x = 0U;
    sys_data.input_current_10x = 0U;
}

/**
 * @brief 判断请求范围是否完全落在控制保持寄存器区。
 * @param startAddr 起始寄存器地址。
 * @param regCount 请求寄存器数量。
 * @return 1 表示合法，0 表示越界或数量为 0。
 * @note 用于 0x03/0x10 的地址范围检查，避免跨区写入。
 */
uint8_t ModbusRegisters_IsControlHoldingRange(uint16_t startAddr, uint16_t regCount)
{
    if ((regCount == 0U) || (startAddr > REG_HOLDING_CONTROL_END))
    {
        return 0U;
    }

    return (regCount <= (uint16_t)(REG_HOLDING_CONTROL_END - startAddr + 1U)) ? 1U : 0U;
}

/**
 * @brief 判断请求范围是否完全落在 UI 注入寄存器区。
 * @param startAddr 起始寄存器地址。
 * @param regCount 请求寄存器数量。
 * @return 1 表示合法，0 表示越界或数量为 0。
 * @note UI 注入区只用于调试，必须整体落在 0x0100~0x012F 内。
 */
uint8_t ModbusRegisters_IsUiInjectHoldingRange(uint16_t startAddr, uint16_t regCount)
{
    if ((regCount == 0U) || (startAddr < REG_UI_INJECT_ENABLE) || (startAddr > REG_UI_INJECT_END))
    {
        return 0U;
    }

    return (regCount <= (uint16_t)(REG_UI_INJECT_END - startAddr + 1U)) ? 1U : 0U;
}

/**
 * @brief 判断请求范围是否完全落在在线参数保持寄存器区。
 * @param startAddr 起始保持寄存器地址。
 * @param regCount 请求寄存器数量。
 * @return 1U 表示范围合法，0U 表示越界或跨区。
 * @note 普通参数区和排气整表区分开判断，避免一次请求跨两个参数区。
 */
uint8_t ModbusRegisters_IsParamHoldingRange(uint16_t startAddr, uint16_t regCount)
{
    uint32_t endAddr = 0U;

    if (regCount == 0U)
    {
        return 0U;
    }

    endAddr = (uint32_t)startAddr + (uint32_t)regCount - 1U;

    if (((startAddr >= REG_PARAM_START) && (startAddr <= REG_PARAM_END)) &&
        (endAddr <= (uint32_t)REG_PARAM_END))
    {
        /* 普通参数允许读写连续 ParamId 区间。 */
        return 1U;
    }

    if ((startAddr == REG_PARAM_PURGE_START) &&
        (regCount == REG_PARAM_PURGE_REGISTER_COUNT) &&
        (endAddr == (uint32_t)REG_PARAM_PURGE_END))
    {
        /* 排气表必须整表读写，避免 UI 或协议层看到半套分档参数。 */
        return 1U;
    }

    return 0U;
}

/**
 * @brief 读取单个保持寄存器缓存值。
 * @param regAddr 保持寄存器地址。
 * @return 寄存器缓存值；未知地址返回 0。
 * @note 地址合法性由调用方先检查，本函数仍保留 default 防御。
 */
uint16_t ModbusRegisters_GetHoldingValue(uint16_t regAddr)
{
    if (ModbusRegisters_IsParamReg(regAddr) != 0U)
    {
        /* 普通在线参数直接从 Param 当前 RAM 缓存读取。 */
        return ParamGetRaw(ModbusRegisters_GetParamId(regAddr));
    }

    if (ModbusRegisters_IsPurgeReg(regAddr) != 0U)
    {
        const ParamData *param = ParamGetAll();
        const HydrogenPurgeParam *purgeTable = kParamDefault.purge;
        uint16_t offset = (uint16_t)(regAddr - REG_PARAM_PURGE_START);
        uint8_t bandIndex = (uint8_t)(offset / REG_PARAM_PURGE_REGS_PER_BAND);
        uint8_t fieldIndex = (uint8_t)(offset % REG_PARAM_PURGE_REGS_PER_BAND);

        if (param != NULL)
        {
            /* 读取当前排气表，便于 UI 打开设置页时显示当前 RAM 参数。 */
            purgeTable = param->purge;
        }

        if (fieldIndex == 0U)
        {
            return purgeTable[bandIndex].current10x;
        }
        if (fieldIndex == 1U)
        {
            return purgeTable[bandIndex].intervalSec;
        }
        return purgeTable[bandIndex].openTime100ms;
    }

    switch (regAddr)
    {
    case REG_SYS_CONTROL:
        return sys_data.system_control;
    case REG_SYS_TARGET_OUTPUT_VOLTAGE_10X:
        return sys_data.target_output_voltage_10x;
    case REG_SYS_INPUT_CURRENT_10X:
        return sys_data.input_current_10x;
    case REG_INLET_VALVE_CONTRL:
        return sys_data.inlet_valve_in;
    case REG_EXHAUST_VALVE_CONTRL:
        return sys_data.exhaust_valve_in;
    case REG_FAN_CONTRL:
        return sys_data.fan_ctrl;
    case REG_DCDC_CONTRL:
        return sys_data.dcdc_ctrl;
    case REG_UI_INJECT_ENABLE:
        return gUiInjectEnable;
    default:
        if ((regAddr >= REG_UI_INJECT_START) && (regAddr <= REG_UI_INJECT_END))
        {
            return gUiInjectRegisters[regAddr - REG_UI_INJECT_START];
        }
        return 0U;
    }
}

/**
 * @brief 校验保持寄存器写入值。
 * @param regAddr 保持寄存器地址。
 * @param regValue 待写入的 16 位寄存器值。
 * @return 1 表示合法，0 表示非法。
 * @note 目标电压和输入电流在这里做上限保护，避免非法值进入 DCDC 参数。
 */
uint8_t ModbusRegisters_ValidateHoldingValue(uint16_t regAddr, uint16_t regValue)
{
    if (ModbusRegisters_IsParamReg(regAddr) != 0U)
    {
        /* 普通参数预校验只检查合法性，不修改 RAM 参数。 */
        return (ParamCanSet(ModbusRegisters_GetParamId(regAddr), regValue) == SUCCESS) ? 1U : 0U;
    }

    if (ModbusRegisters_IsPurgeReg(regAddr) != 0U)
    {
        uint16_t offset = (uint16_t)(regAddr - REG_PARAM_PURGE_START);
        uint8_t fieldIndex = (uint8_t)(offset % REG_PARAM_PURGE_REGS_PER_BAND);

        if (regValue == 0U)
        {
            /* 排气表三个字段都不允许为 0，否则会造成分档或定时异常。 */
            return 0U;
        }

        if ((fieldIndex != 0U) && (regValue > (uint16_t)UINT8_MAX))
        {
            /* 周期和打开时间仍按 uint8_t 保存，超过 255 会截断，必须拒绝。 */
            return 0U;
        }

        return 1U;
    }

    switch (regAddr)
    {
    case REG_SYS_CONTROL:
        return (((regValue == (uint16_t)CMD_SHUTDOWN) ||
                 (regValue == (uint16_t)CMD_POWERON) ||
                 (regValue == (uint16_t)CMD_EMERGENCY_STOP) ||
                 (regValue == (uint16_t)CMD_RESET)) ? 1U : 0U);
    case REG_SYS_TARGET_OUTPUT_VOLTAGE_10X:
        return (ControlLimits_CheckCurrentDcdcTarget10x(regValue,
                                                        sys_data.input_current_10x) ==
                CONTROL_LIMIT_RESULT_OK) ? 1U : 0U;
    case REG_SYS_INPUT_CURRENT_10X:
        return (ControlLimits_CheckDcdcInputCurrent10x(regValue) ==
                CONTROL_LIMIT_RESULT_OK) ? 1U : 0U;
    case REG_INLET_VALVE_CONTRL:
    case REG_EXHAUST_VALVE_CONTRL:
    case REG_FAN_CONTRL:
    case REG_DCDC_CONTRL:
        return 1U;
    case REG_UI_INJECT_ENABLE:
        return (regValue <= 1U) ? 1U : 0U;
    default:
        if ((regAddr >= REG_UI_INJECT_START) && (regAddr <= REG_UI_INJECT_END))
        {
            return 1U;
        }
        return 0U;
    }
}

/**
 * @brief 校验整帧保持寄存器写入。
 * @param startAddr 起始保持寄存器地址。
 * @param regCount 写入寄存器数量。
 * @param regValues 写入值数组，长度至少为 regCount。
 * @return 1U 表示整帧合法，0U 表示存在非法值。
 * @note 排气参数必须一次写完整 15 个寄存器，避免半套排气表进入运行逻辑。
 */
uint8_t ModbusRegisters_ValidateHoldingFrame(uint16_t startAddr, uint16_t regCount, const uint16_t *regValues)
{
    uint16_t index = 0U;

    if ((regValues == NULL) || (regCount == 0U))
    {
        return 0U;
    }

    if ((startAddr >= REG_PARAM_PURGE_START) && (startAddr <= REG_PARAM_PURGE_END))
    {
        HydrogenPurgeParam purgeTable[HYDROGEN_CONTROL_PURGE_PARAM_COUNT];

        if ((startAddr != REG_PARAM_PURGE_START) ||
            (regCount != REG_PARAM_PURGE_REGISTER_COUNT))
        {
            /* 排气表写入必须完整覆盖 5 档，禁止局部写入造成策略半更新。 */
            return 0U;
        }

        for (index = 0U; index < regCount; index++)
        {
            if (ModbusRegisters_ValidateHoldingValue((uint16_t)(startAddr + index), regValues[index]) == 0U)
            {
                return 0U;
            }
        }

        ModbusRegisters_BuildPurgeTable(regValues, purgeTable);
        return (ParamCheckPurgeTable(purgeTable, HYDROGEN_CONTROL_PURGE_PARAM_COUNT) == SUCCESS) ? 1U : 0U;
    }

    for (index = 0U; index < regCount; index++)
    {
        if (ModbusRegisters_ValidateHoldingValue((uint16_t)(startAddr + index), regValues[index]) == 0U)
        {
            return 0U;
        }
    }

    return 1U;
}

/**
 * @brief 判断写入前是否需要同步 UI 注入缓存。
 * @param regAddr 当前写入的保持寄存器地址。
 * @param regValue 当前写入的保持寄存器值。
 * @return 1 表示需要先同步实时值，0 表示不需要。
 * @note 注入从关闭切到打开时先拷贝实时快照，防止未写字段直接显示为 0。
 */
uint8_t ModbusRegisters_ShouldSyncUiInject(uint16_t regAddr, uint16_t regValue)
{
    if ((regAddr == REG_UI_INJECT_ENABLE) &&
        (regValue != 0U) &&
        (gUiInjectEnable == 0U) &&
        (gUiInjectDirty == 0U))
    {
        return 1U;
    }

    return 0U;
}

/**
 * @brief 写入单个保持寄存器，并执行对应副作用。
 * @param regAddr 保持寄存器地址。
 * @param regValue 待写入的寄存器值。
 * @return 无。
 * @note 调用前必须先通过 ModbusRegisters_ValidateHoldingValue() 校验。
 */
void ModbusRegisters_SetHoldingValue(uint16_t regAddr, uint16_t regValue)
{
    if (ModbusRegisters_IsParamReg(regAddr) != 0U)
    {
        /* 普通在线参数只写 RAM，不直接控制硬件；非法值已在写入前拦截。 */
        (void)ParamSet(ModbusRegisters_GetParamId(regAddr), regValue);
        return;
    }

    if (ModbusRegisters_IsPurgeReg(regAddr) != 0U)
    {
        /* 排气表必须整帧提交，单寄存器写入在这里不做副作用，避免半套参数生效。 */
        return;
    }

    switch (regAddr)
    {
    case REG_SYS_CONTROL:
        sys_data.system_control = regValue;
        ModbusRegisters_ExecuteSystemCommand((SystemCommand)regValue);
        break;

    case REG_SYS_TARGET_OUTPUT_VOLTAGE_10X:
        /* 寄存器单位固定为 0.1V，不恢复旧请求功率语义。 */
        sys_data.target_output_voltage_10x = regValue;
        TargetVoltage = ((float)regValue) * 0.1f;
        break;

    case REG_SYS_INPUT_CURRENT_10X:
        /* 寄存器单位固定为 0.1A，上位机写入值直接作为输入电流目标。 */
        sys_data.input_current_10x = regValue;
        TargetCurrent = ((float)regValue) * 0.1f;
        break;

    case REG_INLET_VALVE_CONTRL:
        /* 调试寄存器只表示命令输出，阀无反馈，不在这里判断阀故障。 */
        sys_data.inlet_valve_in = regValue;
        if (regValue != 0U)
        {
            HSD_H2in_ctrl_ENABLE;
        }
        else
        {
            HSD_H2in_ctrl_DISABLE;
        }
        ModbusRegisters_SubmitValveCommand((uint16_t)CONTROL_COMMAND_VALVE_MASK_INLET,
                                           regValue);
        break;

    case REG_EXHAUST_VALVE_CONTRL:
        /* 调试寄存器只表示命令输出，排气阀无反馈。 */
        sys_data.exhaust_valve_in = regValue;
        HydrogenControlSetPurgeOutput((regValue != 0U) ? 1U : 0U);
        ModbusRegisters_SubmitValveCommand((uint16_t)CONTROL_COMMAND_VALVE_MASK_PURGE,
                                           regValue);
        break;

    case REG_FAN_CONTRL:
        /* 风扇调试命令只改 TIM1_CH1 占空比，不改变温控策略的正式入口。 */
        sys_data.fan_ctrl = regValue;
        ModbusSetFanDuty(regValue);
        ModbusRegisters_SubmitFanCommand(regValue);
        break;

    case REG_DCDC_CONTRL:
        /* 保留旧调试标志，避免影响 DCDC_TEST_Driver 当前运行逻辑。 */
        sys_data.dcdc_ctrl = regValue;
        DCDC_Test_Contrl_Flag = 1U;
        break;

    case REG_UI_INJECT_ENABLE:
        /* 关闭注入时清脏标志，下一次打开前可重新同步实时快照。 */
        gUiInjectEnable = (regValue != 0U) ? 1U : 0U;
        if (gUiInjectEnable == 0U)
        {
            gUiInjectDirty = 0U;
        }
        break;

    default:
        if ((regAddr >= REG_UI_INJECT_START) && (regAddr <= REG_UI_INJECT_END))
        {
            gUiInjectRegisters[regAddr - REG_UI_INJECT_START] = regValue;
            gUiInjectDirty = 1U;
        }
        break;
    }
}

/**
 * @brief 写入一帧保持寄存器。
 * @param startAddr 起始保持寄存器地址。
 * @param regCount 写入寄存器数量。
 * @param regValues 写入值数组，长度至少为 regCount。
 * @return 无。
 * @note 普通寄存器逐个写；排气 5 档参数必须整表一次性写入 Param。
 */
void ModbusRegisters_SetHoldingFrame(uint16_t startAddr, uint16_t regCount, const uint16_t *regValues)
{
    uint16_t index = 0U;

    if ((regValues == NULL) || (regCount == 0U))
    {
        return;
    }

    if ((startAddr == REG_PARAM_PURGE_START) && (regCount == REG_PARAM_PURGE_REGISTER_COUNT))
    {
        HydrogenPurgeParam purgeTable[HYDROGEN_CONTROL_PURGE_PARAM_COUNT];

        /* 整表已在 ValidateHoldingFrame() 校验，这里只构造并一次性替换当前排气参数。 */
        ModbusRegisters_BuildPurgeTable(regValues, purgeTable);
        (void)ParamSetPurgeTable(purgeTable, HYDROGEN_CONTROL_PURGE_PARAM_COUNT);
        return;
    }

    for (index = 0U; index < regCount; index++)
    {
        ModbusRegisters_SetHoldingValue((uint16_t)(startAddr + index), regValues[index]);
    }
}

/**
 * @brief 在 0x10 整帧写入完成后提交 DCDC 目标。
 * @param startAddr 本帧写入起始保持寄存器地址。
 * @param regCount 本帧写入寄存器数量。
 * @return 无。
 * @note 只有本帧覆盖目标电压或输入限流寄存器，且原始 0.1 单位值相对上次提交发生变化时，
 *       才调用 DCDC_SetTargets()。这样可以避免 UI 同一帧写两个寄存器时出现“新电压+旧电流”的中间提交。
 */
void ModbusRegisters_CommitDcdcTargetsIfTouched(uint16_t startAddr, uint16_t regCount)
{
    uint32_t writeStart = (uint32_t)startAddr;
    uint32_t writeEnd;
    uint16_t voltage10x;
    uint16_t current10x;
    uint8_t targetTouched = 0U;

    if (regCount == 0U)
    {
        /* 防御异常调用：0 个寄存器不可能包含 DCDC 目标，直接返回。 */
        return;
    }

    writeEnd = writeStart + (uint32_t)regCount - 1U;

    if ((writeStart <= (uint32_t)REG_SYS_TARGET_OUTPUT_VOLTAGE_10X) &&
        (writeEnd >= (uint32_t)REG_SYS_TARGET_OUTPUT_VOLTAGE_10X))
    {
        targetTouched = 1U;
    }

    if ((writeStart <= (uint32_t)REG_SYS_INPUT_CURRENT_10X) &&
        (writeEnd >= (uint32_t)REG_SYS_INPUT_CURRENT_10X))
    {
        targetTouched = 1U;
    }

    if (targetTouched == 0U)
    {
        /* 本帧没有写 0x0001/0x0002，不需要打扰 DCDC 控制线程。 */
        return;
    }

    voltage10x = sys_data.target_output_voltage_10x;
    current10x = sys_data.input_current_10x;

    if (ControlLimits_CheckCurrentDcdcTarget10x(voltage10x, current10x) !=
        CONTROL_LIMIT_RESULT_OK)
    {
        /* 防御性校验：正常路径已在写寄存器前返回 0x90 03，这里防止旧入口或单独写电流时把非法目标提交给 DCDC。 */
        return;
    }

    if ((gDcdcTargetCommitted == 0U) ||
        (voltage10x != gLastCommittedDcdcTargetVoltage10x) ||
        (current10x != gLastCommittedDcdcInputCurrent10x))
    {
        /* 只提交变化后的整组目标；DCDC 内部继续负责限幅、斜坡和控制环使用时机。 */
        /* TargetVoltage/TargetCurrent 是系统当前目标值，DCDC 提交也统一使用这两个浮点目标。 */
        DCDC_SetTargets(TargetVoltage, TargetCurrent);

        gLastCommittedDcdcTargetVoltage10x = voltage10x;
        gLastCommittedDcdcInputCurrent10x = current10x;
        gDcdcTargetCommitted = 1U;
        ModbusRegisters_SubmitTargetCommand(voltage10x, current10x);
    }
}

/**
 * @brief 将一个 UI 输入寄存器地址映射为实时值。
 * @param regAddr UI 输入寄存器地址。
 * @param diagnosticInfo 诊断快照指针，不能为空。
 * @param stateOutput 状态机输出快照指针，不能为空。
 * @return 寄存器实时值；空指针或未知地址返回 0。
 * @note 本函数只读缓存和快照，不触发 ADC 重计算或控制动作。
 */
static uint16_t ModbusRegisters_GetUiLiveValue(uint16_t regAddr,
                                               const DiagnosticInfo *diagnosticInfo,
                                               const StateMachineOutput *stateOutput)
{
    if ((diagnosticInfo == NULL) || (stateOutput == NULL))
    {
        return 0U;
    }

    switch (regAddr)
    {
    case REG_UI_PAYLOAD_VERSION:
        return MODBUS_DIAG_REGISTER_VERSION;
    case REG_UI_CURRENT_STATUS:
        return diagnosticInfo->currentStatus;
    case REG_UI_LAST_STATUS:
        return diagnosticInfo->lastStatus;
    case REG_UI_SEVERITY:
        return (uint16_t)g_sys_data.active_error_severity;
    case REG_UI_SYSTEM_VOLTAGE_10X:
        return sys_data.system_voltage;
    case REG_UI_SYSTEM_CURRENT_10X:
        return sys_data.system_current;
    case REG_UI_STACK_VOLTAGE_10X:
        return sys_data.stack_voltage;
    case REG_UI_STACK_CURRENT_10X:
        return sys_data.stack_current;
    case REG_UI_STACK_TEMP_C:
        return (uint16_t)sys_data.stack_temp;
    case REG_UI_IN_H2_PRESSURE_KPA:
        return sys_data.hydrogen_pressure;
    case REG_UI_FAN_DUTY_PCT:
        return sys_data.fan_opening;
    case REG_UI_VALVE_STATUS_BITS:
        return ModbusRegisters_GetValveStatusBits(stateOutput);
    case REG_UI_CURRENT_FAULT_CODE:
        return (uint16_t)g_sys_data.active_error_code;
    case REG_UI_LAST_FAULT_CODE:
        return (uint16_t)g_sys_data.last_error_code;
    case REG_UI_DCDC_FAULT_CODE:
        /* UI 当前 DCDC 故障只读显示锁存值；原始 DCDC 内部码可能是上一轮残留。 */
        return BAT_realtimeInfo.DcErrFlag;
    case REG_UI_PROTECT_SOURCE:
        return g_sys_data.active_protect_source;
    case REG_UI_PROTECTION_TRIGGER_COUNT:
        return g_sys_data.protection_trigger_count;
    case REG_UI_SENSOR_SELF_CHECK_BITS:
        return ui_sensor_self_check.all;
    case REG_UI_START_CONDITION_BITS:
        return ui_start_condition_bits;
    case REG_UI_START_BLOCK_REASON:
        return ui_start_block_reason;
    case REG_UI_RESET_REASON:
        return ui_reset_reason;
    case REG_UI_STATE_MACHINE_STATE:
        return stateOutput->state;
    case REG_UI_STATE_MACHINE_LAST:
        return stateOutput->lastState;
    case REG_UI_DCDC_ENABLE:
        return stateOutput->dcdcEnable;
    case REG_UI_DCDC_TARGET_VOLTAGE_10X:
        return stateOutput->dcdcTargetV10x;
    case REG_UI_DCDC_TARGET_CURRENT_10X:
        return stateOutput->dcdcTargetI10x;
    case REG_UI_EVENT_TICK_HIGH:
        return (uint16_t)((diagnosticInfo->tickMs >> 16U) & 0xFFFFU);
    case REG_UI_EVENT_TICK_LOW:
        return (uint16_t)(diagnosticInfo->tickMs & 0xFFFFU);
    case REG_UI_SNAPSHOT_PILE_VOLTAGE_10X:
        return diagnosticInfo->pileVoltage10x;
    case REG_UI_SNAPSHOT_PILE_CURRENT_10X:
        return diagnosticInfo->pileCurrent10x;
    case REG_UI_SNAPSHOT_DC_VOLTAGE_10X:
        return diagnosticInfo->dcVoltage10x;
    case REG_UI_SNAPSHOT_DC_CURRENT_10X:
        return diagnosticInfo->dcCurrent10x;
    case REG_UI_SNAPSHOT_PILE_TEMP_C:
        return (uint16_t)diagnosticInfo->pileTempC;
    case REG_UI_SNAPSHOT_DC_TEMP_C:
        return (uint16_t)diagnosticInfo->dcTempC;
    case REG_UI_SNAPSHOT_ENV_TEMP_C:
        return (uint16_t)diagnosticInfo->envTempC;
    case REG_UI_SNAPSHOT_IN_H2_PRESSURE_10X:
        return diagnosticInfo->inH2Pressure10x;
    case REG_UI_SNAPSHOT_BOTTLE_H2_PRESSURE_10X:
        /* 保留旧地址但不再绑定诊断结构体，避免氢瓶压力闭环重新进入运行语义。 */
        return 0U;
    case REG_UI_DEVICE_ID_HIGH:
        return ModbusRegisters_GetDeviceIdHigh();
    case REG_UI_DEVICE_ID_LOW:
        return ModbusRegisters_GetDeviceIdLow();
    case REG_UI_HARDWARE_VERSION:
        return ModbusRegisters_GetHardwareVersion();
    case REG_UI_SOFTWARE_VERSION_HIGH:
        return ModbusRegisters_ParseSoftwareVersionPart(0U);
    case REG_UI_SOFTWARE_VERSION_LOW:
        return ModbusRegisters_ParseSoftwareVersionPart(4U);
    case REG_UI_ACTIVE_FAULT_BITS_LOW:
        return g_sys_data.active_fault_bits_low;
    case REG_UI_ACTIVE_FAULT_BITS_HIGH:
        return g_sys_data.active_fault_bits_high;
    case REG_UI_PURGE_OPEN_COUNT_LOW:
        return (uint16_t)(HydrogenControlGetPurgeCount() & MODBUS_U32_LOW_MASK);
    case REG_UI_PURGE_OPEN_COUNT_HIGH:
        return (uint16_t)((HydrogenControlGetPurgeCount() >> MODBUS_U32_HIGH_SHIFT) & MODBUS_U32_LOW_MASK);
    case REG_UI_PURGE_OPEN_TIME_MS_LOW:
        return (uint16_t)(HydrogenControlGetPurgeOpenMs() & MODBUS_U32_LOW_MASK);
    case REG_UI_PURGE_OPEN_TIME_MS_HIGH:
        return (uint16_t)((HydrogenControlGetPurgeOpenMs() >> MODBUS_U32_HIGH_SHIFT) & MODBUS_U32_LOW_MASK);
    default:
        return 0U;
    }
}

/**
 * @brief 读取单个 UI 输入寄存器。
 * @param regAddr UI 输入寄存器地址。
 * @param diagnosticInfo 诊断快照指针，不能为空。
 * @param stateOutput 状态机输出快照指针，不能为空。
 * @return 注入打开时返回注入缓存，否则返回实时值。
 * @note 注入缓存从 0x0001 开始镜像，协议版本号始终返回实时版本。
 */
uint16_t ModbusRegisters_GetUiValue(uint16_t regAddr,
                                    const DiagnosticInfo *diagnosticInfo,
                                    const StateMachineOutput *stateOutput)
{
    if ((gUiInjectEnable != 0U) &&
        (regAddr >= REG_UI_CURRENT_STATUS) &&
        (regAddr < MODBUS_INPUT_REGISTER_COUNT))
    {
        return gUiInjectRegisters[regAddr - REG_UI_CURRENT_STATUS];
    }

    return ModbusRegisters_GetUiLiveValue(regAddr, diagnosticInfo, stateOutput);
}

/**
 * @brief 同步 UI 注入缓存为当前实时值。
 * @param 无。
 * @return 无。
 * @note 开启注入前调用一次，防止 UI 未写字段显示为 0 造成误判。
 */
void ModbusRegisters_SyncUiInject(void)
{
    DiagnosticInfo diagnosticInfo = {0U};
    StateMachineOutput stateOutput = {0U};
    uint16_t regAddr = 0U;

    DiagnosticGetInfo(&diagnosticInfo);
    StateMachineGetOutput(&stateOutput);

    for (regAddr = REG_UI_CURRENT_STATUS; regAddr < MODBUS_INPUT_REGISTER_COUNT; regAddr++)
    {
        gUiInjectRegisters[regAddr - REG_UI_CURRENT_STATUS] =
            ModbusRegisters_GetUiLiveValue(regAddr, &diagnosticInfo, &stateOutput);
    }

    gUiInjectDirty = 0U;
}

/**
 * @brief 周期刷新 UI 寄存器使用的实时测量缓存。
 * @param 无。
 * @return 无。
 * @note 该函数只读取已有缓存，不直接触发 ADC 重计算，避免通信轮询影响控制周期。
 */
void update_system_data(void)
{
    float stackCurrentRaw = DCDC_Current_IN;      /* 电堆输入电流原始采样值，单位 A；保护和 DCDC 控制链仍使用该值。 */
    float stackCurrentForUi = stackCurrentRaw;    /* UI/CSV 使用的电堆电流值，运行时会做显示滤波。 */

    if (BAT_realtimeInfo.systemStatus == SYSTEM_SELF_TESTING)
    {
        sys_data.system_status = STATUS_INIT;
        sys_data.fault_level = FAULT_NONE;
    }
    else if ((BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY) ||
             (BAT_realtimeInfo.systemStatus == SYSTEM_STARTING))
    {
        sys_data.system_status = STATUS_STANDBY;
        sys_data.fault_level = FAULT_NONE;
    }
    else if (BAT_realtimeInfo.systemStatus == SYSTEM_RUNNING)
    {
        sys_data.system_status = STATUS_RUNNING;
        sys_data.fault_level = FAULT_NONE;
    }
    else if (BAT_realtimeInfo.systemStatus == SYSTEM_ALARM)
    {
        /* 一级报警仍属于可恢复运行态，但 UI 事件等级要显示 WARNING。 */
        sys_data.system_status = STATUS_FAULT;
        sys_data.fault_level = FAULT_WARNING;
    }
    else if ((BAT_realtimeInfo.systemStatus == SYSTEM_SHUTTING_DOWN) &&
             (ui_reset_reason == UI_RESET_REASON_PROTECT_SHUTDOWN))
    {
        /* 保护停机过渡对外仍是关机中，但故障等级要立即显示为 FAULT。 */
        sys_data.system_status = STATUS_FAULT;
        sys_data.fault_level = FAULT_ERROR;
    }
    else if (BAT_realtimeInfo.systemStatus >= SYSTEM_PROTECT_SHUTDOWN)
    {
        sys_data.system_status = STATUS_FAULT;
        sys_data.fault_level = FAULT_ERROR;
    }
    else
    {
        /* 未覆盖的新旧状态保持上一帧缓存，避免 UI 被未知状态瞬间清零。 */
    }

    /* 以下调试变量保留旧链接关系，当前寄存器刷新不使用它们。 */
    extern uint16_t debug_step;
    extern SystemState_t system_state;
    extern float duty_cyclexx;
    (void)debug_step;
    (void)system_state;
    (void)duty_cyclexx;

    if (BAT_realtimeInfo.systemStatus == SYSTEM_RUNNING)
    {
        uint32_t nowTickMs = HAL_GetTick();

        if (gStackCurrentDisplayFilterReady == 0U)
        {
            /* 运行首帧用当前采样初始化，避免 UI 曲线从 0A 慢慢追到真实电流。 */
            gStackCurrentDisplayFiltered = stackCurrentRaw;
            gStackCurrentDisplayFilterReady = 1U;
            gStackCurrentDisplayFilterLastMs = nowTickMs;
        }
        else if ((nowTickMs - gStackCurrentDisplayFilterLastMs) >= MODBUS_STACK_CURRENT_DISPLAY_FILTER_PERIOD_MS)
        {
            /* 按固定时间更新显示滤波，避免 update_system_data() 调用频率变化导致滤波强度失真。 */
            gStackCurrentDisplayFiltered +=
                MODBUS_STACK_CURRENT_DISPLAY_FILTER_ALPHA *
                (stackCurrentRaw - gStackCurrentDisplayFiltered);
            gStackCurrentDisplayFilterLastMs = nowTickMs;
        }
        else
        {
            /* 两次显示滤波之间保持上一次值，避免高频 ADC 噪声直接进入 UI/CSV。 */
        }

        stackCurrentForUi = gStackCurrentDisplayFiltered;
    }
    else
    {
        /* 非运行状态不继承滤波记忆，避免停机或下次启动时 UI 显示旧的 5A 电流。 */
        gStackCurrentDisplayFiltered = stackCurrentRaw;
        gStackCurrentDisplayFilterReady = 0U;
        gStackCurrentDisplayFilterLastMs = 0U;
        stackCurrentForUi = stackCurrentRaw;
    }

    /* 物理量统一从已有缓存读取，缩放到 Modbus 16 位寄存器单位。 */
    sys_data.output_power = ModbusRegisters_ClampFloatToU16(DCDC_Current_OUT * DCDC_Voltage_OUT);
    sys_data.system_voltage = ModbusRegisters_ClampFloatToU16(DCDC_Voltage_OUT * 10.0f);
    sys_data.system_current = ModbusRegisters_ClampFloatToU16(DCDC_Current_OUT * 10.0f);
    sys_data.stack_voltage = ModbusRegisters_ClampFloatToU16(DCDC_Voltage_IN * 10.0f);
    sys_data.stack_current = ModbusRegisters_ClampFloatToU16(stackCurrentForUi * 10.0f);

#if (SWO_LOG_DCDC_SNAPSHOT_ENABLE != 0U)
    {
        uint32_t logTickMs = HAL_GetTick();

        if ((logTickMs - gStackCurrentDebugLogLastMs) >= MODBUS_STACK_CURRENT_DEBUG_LOG_PERIOD_MS)
        {
            gStackCurrentDebugLogLastMs = logTickMs;

            /* 低频打印 UI 电流链路：raw 对应 ADC 原始输入电流，ui 对应最终上传到 UI/CSV 的显示电流。 */
            SWO_LogEventI32("MODBUS",
                            "uiCur10",
                            (int32_t)(stackCurrentRaw * 10.0f),
                            (int32_t)(stackCurrentForUi * 10.0f),
                            (int32_t)BAT_realtimeInfo.systemStatus);
        }
    }
#endif

    sys_data.stack_temp = Pile_Temperature;
    sys_data.hydrogen_pressure = ModbusRegisters_ClampFloatToU16(inH2Pressure);
    sys_data.fan_opening = FAN_Duty_Data;
    sys_data.fault_code1 = (uint16_t)g_sys_data.active_error_code;
    /* 兼容旧快照字段：fault_code2 也使用当前显示锁存值，不直接暴露 DCDC 原始残留码。 */
    sys_data.fault_code2 = BAT_realtimeInfo.DcErrFlag;
}
