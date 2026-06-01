/**
 * @file control_command.c
 * @brief 统一控制命令影子调度层实现。
 *
 * 本文件把 Modbus、CAN 和后续 4G 的控制请求统一保存为 ControlCommand。
 * 当前阶段只做影子记录、动作/参数分槽和重复命令过滤，不直接驱动状态机、
 * DCDC、阀或风扇。
 *
 * 对外入口：
 * 1. ControlCommand_Init()：上电初始化时调用。
 * 2. ControlCommand_Submit()：协议解析层提交命令时调用。
 * 3. ControlCommand_Peek()/ControlCommand_Consume()：后续状态机统一消费动作槽时调用。
 * 4. ControlCommand_GetSnapshot()：UI/SWO 诊断读取快照时调用。
 */

#include "control_command.h"

#include <string.h>

#include "swo_log.h"

/** 命令优先级：无效命令最低。 */
#define CONTROL_COMMAND_PRIORITY_NONE 0U
/** 命令优先级：开机命令。 */
#define CONTROL_COMMAND_PRIORITY_START 2U
/** 命令优先级：关机和复位命令。 */
#define CONTROL_COMMAND_PRIORITY_STOP_RESET 3U
/** 命令优先级：急停命令。 */
#define CONTROL_COMMAND_PRIORITY_ESTOP 4U
/** 目标电压/电流命令按 0.1 单位保存，SWO 人读日志除以 10 显示 V/A 整数。 */
#define CONTROL_COMMAND_VALUE_SCALE_10X 10U

/** 动作槽是否有待处理命令，0=无，1=有。 */
static uint8_t gControlCommandHasActionPending = 0U;
/** 动作槽命令，保存 START/STOP/RESET/ESTOP。 */
static ControlCommand gControlCommandActionPending;
/** 目标参数槽是否已有有效缓存，0=无，1=有。 */
static uint8_t gControlCommandHasTargetCache = 0U;
/** 目标参数槽，保存目标输出电压和输入电流限制。 */
static ControlCommand gControlCommandTargetCache;
/** 风扇参数槽是否已有有效缓存，0=无，1=有。 */
static uint8_t gControlCommandHasFanCache = 0U;
/** 风扇参数槽，保存风扇占空比。 */
static ControlCommand gControlCommandFanCache;
/** 阀参数槽是否已有有效缓存，0=无，1=有。 */
static uint8_t gControlCommandHasValveCache = 0U;
/** 阀参数槽，保存进氢阀和排气阀命令。 */
static ControlCommand gControlCommandValveCache;
/** 最近一次提交命令快照。 */
static ControlCommand gControlCommandLastSubmitted;
/** 最近一次接受命令快照。 */
static ControlCommand gControlCommandLastAccepted;
/** 最近一次拒绝命令快照。 */
static ControlCommand gControlCommandLastRejected;
/** 最近一次去重命令快照。 */
static ControlCommand gControlCommandLastDuplicate;
/** 最近一次拒绝原因。 */
static ControlCommandRejectReason gControlCommandLastRejectReason = CONTROL_COMMAND_REJECT_NONE;
/** 提交次数统计。 */
static uint32_t gControlCommandSubmitCount = 0U;
/** 接受次数统计。 */
static uint32_t gControlCommandAcceptedCount = 0U;
/** 拒绝次数统计。 */
static uint32_t gControlCommandRejectedCount = 0U;
/** 去重次数统计。 */
static uint32_t gControlCommandDuplicateCount = 0U;
/** 消费次数统计。 */
static uint32_t gControlCommandConsumedCount = 0U;
/** 命令序号，接受命令时递增。 */
static uint32_t gControlCommandSequence = 0U;

/**
 * @brief 清空一条命令结构体。
 * @param command 待清空命令指针。
 * @return 无。
 * @note 集中清零避免遗漏字段，空指针时直接返回。
 */
static void ControlCommand_ClearCommand(ControlCommand *command)
{
    if (command == (ControlCommand *)0)
    {
        return;
    }

    (void)memset(command, 0, sizeof(ControlCommand));
}

/**
 * @brief 获取动作命令优先级。
 * @param type 命令类型。
 * @return 数值越大优先级越高；非动作命令返回 0。
 * @note 仅动作槽使用优先级，参数命令不参与动作抢占，避免参数被开停机挤掉。
 */
static uint8_t ControlCommand_GetActionPriority(ControlCommandType type)
{
    switch (type)
    {
    case CONTROL_COMMAND_TYPE_ESTOP:
        return CONTROL_COMMAND_PRIORITY_ESTOP;

    case CONTROL_COMMAND_TYPE_STOP:
    case CONTROL_COMMAND_TYPE_RESET:
        return CONTROL_COMMAND_PRIORITY_STOP_RESET;

    case CONTROL_COMMAND_TYPE_START:
        return CONTROL_COMMAND_PRIORITY_START;

    case CONTROL_COMMAND_TYPE_NONE:
    case CONTROL_COMMAND_TYPE_SET_TARGET:
    case CONTROL_COMMAND_TYPE_SET_FAN:
    case CONTROL_COMMAND_TYPE_SET_VALVE:
    default:
        return CONTROL_COMMAND_PRIORITY_NONE;
    }
}

/**
 * @brief 判断命令类型是否属于动作槽。
 * @param type 命令类型。
 * @return 1 表示动作命令，0 表示非动作命令。
 * @note 动作命令后续由状态机固定周期消费，当前阶段只做影子保存。
 */
static uint8_t ControlCommand_IsActionType(ControlCommandType type)
{
    return (ControlCommand_GetActionPriority(type) != CONTROL_COMMAND_PRIORITY_NONE) ? 1U : 0U;
}

/**
 * @brief 判断命令类型是否为当前支持的参数命令。
 * @param type 命令类型。
 * @return 1 表示参数命令，0 表示非参数命令。
 * @note 参数命令写入独立缓存，不抢占动作槽。
 */
static uint8_t ControlCommand_IsParameterType(ControlCommandType type)
{
    switch (type)
    {
    case CONTROL_COMMAND_TYPE_SET_TARGET:
    case CONTROL_COMMAND_TYPE_SET_FAN:
    case CONTROL_COMMAND_TYPE_SET_VALVE:
        return 1U;

    default:
        return 0U;
    }
}

/**
 * @brief 判断动作命令是否重复。
 * @param cached 已缓存动作命令。
 * @param command 新提交动作命令。
 * @return 1 表示重复，0 表示不重复。
 * @note 来源也参与比较，便于区分 CAN 和 Modbus 对同一动作的诊断记录。
 */
static uint8_t ControlCommand_IsSameAction(const ControlCommand *cached,
                                           const ControlCommand *command)
{
    if ((cached == (const ControlCommand *)0) ||
        (command == (const ControlCommand *)0))
    {
        return 0U;
    }

    if ((cached->type == command->type) &&
        (cached->source == command->source))
    {
        return 1U;
    }

    return 0U;
}

/**
 * @brief 判断目标参数命令是否重复。
 * @param cached 已缓存目标参数命令。
 * @param command 新提交目标参数命令。
 * @return 1 表示重复，0 表示不重复。
 * @note 电压、电流和来源都一致时才去重，避免不同来源的同值写入被诊断吞掉。
 */
static uint8_t ControlCommand_IsSameTarget(const ControlCommand *cached,
                                           const ControlCommand *command)
{
    if ((cached == (const ControlCommand *)0) ||
        (command == (const ControlCommand *)0))
    {
        return 0U;
    }

    if ((cached->source == command->source) &&
        (cached->targetVoltage10x == command->targetVoltage10x) &&
        (cached->inputCurrent10x == command->inputCurrent10x))
    {
        return 1U;
    }

    return 0U;
}

/**
 * @brief 判断风扇参数命令是否重复。
 * @param cached 已缓存风扇命令。
 * @param command 新提交风扇命令。
 * @return 1 表示重复，0 表示不重复。
 * @note 占空比和来源一致时去重，避免周期报文刷屏。
 */
static uint8_t ControlCommand_IsSameFan(const ControlCommand *cached,
                                        const ControlCommand *command)
{
    if ((cached == (const ControlCommand *)0) ||
        (command == (const ControlCommand *)0))
    {
        return 0U;
    }

    if ((cached->source == command->source) &&
        (cached->fanDutyPercent == command->fanDutyPercent))
    {
        return 1U;
    }

    return 0U;
}

/**
 * @brief 判断阀参数命令是否重复。
 * @param cached 已缓存阀命令。
 * @param command 新提交阀命令。
 * @return 1 表示重复，0 表示不重复。
 * @note 阀没有反馈，只按命令输出缓存判断是否重复。
 */
static uint8_t ControlCommand_IsSameValve(const ControlCommand *cached,
                                          const ControlCommand *command)
{
    if ((cached == (const ControlCommand *)0) ||
        (command == (const ControlCommand *)0))
    {
        return 0U;
    }

    if ((cached->source == command->source) &&
        (cached->valveMask == command->valveMask) &&
        (cached->inletValveOn == command->inletValveOn) &&
        (cached->purgeValveOn == command->purgeValveOn))
    {
        return 1U;
    }

    return 0U;
}

/**
 * @brief 记录一次拒绝命令。
 * @param command 被拒绝命令。
 * @param reason 拒绝原因。
 * @return 无。
 * @note 拒绝只影响诊断计数，不改变动作槽或参数槽。
 */
static void ControlCommand_RecordReject(const ControlCommand *command,
                                        ControlCommandRejectReason reason)
{
    if (command != (const ControlCommand *)0)
    {
        gControlCommandLastRejected = *command;
    }
    else
    {
        ControlCommand_ClearCommand(&gControlCommandLastRejected);
    }

    gControlCommandLastRejectReason = reason;
    gControlCommandRejectedCount++;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "reject",
                 (command != (const ControlCommand *)0) ? (uint32_t)command->type : 0U,
                 (uint32_t)reason,
                 gControlCommandRejectedCount);
#endif
}

/**
 * @brief 记录一次重复命令。
 * @param command 被去重命令。
 * @return CONTROL_COMMAND_SUBMIT_DUPLICATE。
 * @note 去重表示命令已收到但没有更新影子槽，用于抑制 CAN 周期帧重复触发。
 */
static ControlCommandSubmitResult ControlCommand_RecordDuplicate(const ControlCommand *command)
{
    if (command != (const ControlCommand *)0)
    {
        gControlCommandLastDuplicate = *command;
    }
    else
    {
        ControlCommand_ClearCommand(&gControlCommandLastDuplicate);
    }

    gControlCommandLastRejectReason = CONTROL_COMMAND_REJECT_NONE;
    gControlCommandDuplicateCount++;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    if ((command != (const ControlCommand *)0) &&
        (command->type == CONTROL_COMMAND_TYPE_SET_TARGET))
    {
        /* CAN 周期帧常被去重，重复目标也打印 V/A，便于现场持续看到 48/10。 */
        SWO_LogEvent("CMD",
                     "target_dup",
                     ((uint32_t)command->targetVoltage10x / CONTROL_COMMAND_VALUE_SCALE_10X),
                     ((uint32_t)command->inputCurrent10x / CONTROL_COMMAND_VALUE_SCALE_10X),
                     gControlCommandDuplicateCount);
    }
    else
    {
        SWO_LogEvent("CMD",
                     "duplicate",
                     (command != (const ControlCommand *)0) ? (uint32_t)command->type : 0U,
                     (command != (const ControlCommand *)0) ? (uint32_t)command->source : 0U,
                     gControlCommandDuplicateCount);
    }
#endif

    return CONTROL_COMMAND_SUBMIT_DUPLICATE;
}

/**
 * @brief 生成带接受序号的命令副本。
 * @param command 输入命令。
 * @param accepted 输出命令副本。
 * @return 无。
 * @note 只有真正更新影子槽时才递增序号，重复命令不递增序号。
 */
static void ControlCommand_MakeAcceptedCopy(const ControlCommand *command,
                                            ControlCommand *accepted)
{
    if ((command == (const ControlCommand *)0) ||
        (accepted == (ControlCommand *)0))
    {
        return;
    }

    *accepted = *command;
    gControlCommandSequence++;
    accepted->sequence = gControlCommandSequence;
    gControlCommandLastAccepted = *accepted;
    gControlCommandAcceptedCount++;
    gControlCommandLastRejectReason = CONTROL_COMMAND_REJECT_NONE;
}

/**
 * @brief 接受动作命令并更新动作槽。
 * @param command 待接受动作命令。
 * @return CONTROL_COMMAND_SUBMIT_ACCEPTED。
 * @note 动作槽只保存最后一个允许执行的动作命令，后续由状态机固定周期消费。
 */
static ControlCommandSubmitResult ControlCommand_AcceptAction(const ControlCommand *command)
{
    ControlCommand accepted;

    ControlCommand_ClearCommand(&accepted);
    ControlCommand_MakeAcceptedCopy(command, &accepted);
    gControlCommandActionPending = accepted;
    gControlCommandHasActionPending = 1U;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "action_accept",
                 (uint32_t)accepted.type,
                 (uint32_t)accepted.source,
                 accepted.sequence);
#endif

    return CONTROL_COMMAND_SUBMIT_ACCEPTED;
}

/**
 * @brief 接受目标参数命令并更新目标参数槽。
 * @param command 待接受目标参数命令。
 * @return CONTROL_COMMAND_SUBMIT_ACCEPTED。
 * @note 目标参数不抢占动作槽，避免开停机命令导致电压电流设置丢失。
 */
static ControlCommandSubmitResult ControlCommand_AcceptTarget(const ControlCommand *command)
{
    ControlCommand accepted;

    ControlCommand_ClearCommand(&accepted);
    ControlCommand_MakeAcceptedCopy(command, &accepted);
    gControlCommandTargetCache = accepted;
    gControlCommandHasTargetCache = 1U;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "target_accept",
                 ((uint32_t)accepted.targetVoltage10x / CONTROL_COMMAND_VALUE_SCALE_10X),
                 ((uint32_t)accepted.inputCurrent10x / CONTROL_COMMAND_VALUE_SCALE_10X),
                 accepted.sequence);
#endif

    return CONTROL_COMMAND_SUBMIT_ACCEPTED;
}

/**
 * @brief 接受风扇参数命令并更新风扇参数槽。
 * @param command 待接受风扇参数命令。
 * @return CONTROL_COMMAND_SUBMIT_ACCEPTED。
 * @note 当前只缓存影子值，不直接写 PWM。
 */
static ControlCommandSubmitResult ControlCommand_AcceptFan(const ControlCommand *command)
{
    ControlCommand accepted;

    ControlCommand_ClearCommand(&accepted);
    ControlCommand_MakeAcceptedCopy(command, &accepted);
    gControlCommandFanCache = accepted;
    gControlCommandHasFanCache = 1U;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "fan_accept",
                 (uint32_t)accepted.source,
                 (uint32_t)accepted.fanDutyPercent,
                 accepted.sequence);
#endif

    return CONTROL_COMMAND_SUBMIT_ACCEPTED;
}

/**
 * @brief 接受阀参数命令并更新阀参数槽。
 * @param command 待接受阀参数命令。
 * @return CONTROL_COMMAND_SUBMIT_ACCEPTED。
 * @note 阀没有反馈，影子槽只保存命令输出意图。
 */
static ControlCommandSubmitResult ControlCommand_AcceptValve(const ControlCommand *command)
{
    ControlCommand accepted;

    ControlCommand_ClearCommand(&accepted);
    ControlCommand_MakeAcceptedCopy(command, &accepted);
    gControlCommandValveCache = accepted;
    gControlCommandHasValveCache = 1U;

#if (SWO_LOG_COMMAND_ENABLE != 0U)
    SWO_LogEvent("CMD",
                 "valve_accept",
                 (uint32_t)accepted.source,
                 (uint32_t)accepted.valveMask,
                 accepted.sequence);
#endif

    return CONTROL_COMMAND_SUBMIT_ACCEPTED;
}

/**
 * @brief 提交动作命令到动作槽。
 * @param command 待提交动作命令。
 * @return 接受、拒绝或去重结果。
 * @note 高优先级动作可以覆盖低优先级动作；相同来源的相同动作会被去重。
 */
static ControlCommandSubmitResult ControlCommand_SubmitAction(const ControlCommand *command)
{
    uint8_t newPriority = CONTROL_COMMAND_PRIORITY_NONE;
    uint8_t pendingPriority = CONTROL_COMMAND_PRIORITY_NONE;

    if (command == (const ControlCommand *)0)
    {
        ControlCommand_RecordReject((const ControlCommand *)0,
                                    CONTROL_COMMAND_REJECT_NULL_POINTER);
        return CONTROL_COMMAND_SUBMIT_REJECTED;
    }

    if ((gControlCommandHasActionPending != 0U) &&
        (ControlCommand_IsSameAction(&gControlCommandActionPending, command) != 0U))
    {
        return ControlCommand_RecordDuplicate(command);
    }

    newPriority = ControlCommand_GetActionPriority(command->type);
    pendingPriority = ControlCommand_GetActionPriority(gControlCommandActionPending.type);

    if ((gControlCommandHasActionPending != 0U) && (newPriority < pendingPriority))
    {
        /* 低优先级动作不能覆盖急停、关机或复位等关键停机请求。 */
        ControlCommand_RecordReject(command,
                                    CONTROL_COMMAND_REJECT_LOWER_PRIORITY);
        return CONTROL_COMMAND_SUBMIT_REJECTED;
    }

    return ControlCommand_AcceptAction(command);
}

/**
 * @brief 提交参数命令到对应参数槽。
 * @param command 待提交参数命令。
 * @return 接受、拒绝或去重结果。
 * @note 参数命令彼此分槽缓存，不参与动作槽优先级抢占。
 */
static ControlCommandSubmitResult ControlCommand_SubmitParameter(const ControlCommand *command)
{
    if (command == (const ControlCommand *)0)
    {
        ControlCommand_RecordReject((const ControlCommand *)0,
                                    CONTROL_COMMAND_REJECT_NULL_POINTER);
        return CONTROL_COMMAND_SUBMIT_REJECTED;
    }

    switch (command->type)
    {
    case CONTROL_COMMAND_TYPE_SET_TARGET:
        if ((gControlCommandHasTargetCache != 0U) &&
            (ControlCommand_IsSameTarget(&gControlCommandTargetCache, command) != 0U))
        {
            return ControlCommand_RecordDuplicate(command);
        }
        return ControlCommand_AcceptTarget(command);

    case CONTROL_COMMAND_TYPE_SET_FAN:
        if ((gControlCommandHasFanCache != 0U) &&
            (ControlCommand_IsSameFan(&gControlCommandFanCache, command) != 0U))
        {
            return ControlCommand_RecordDuplicate(command);
        }
        return ControlCommand_AcceptFan(command);

    case CONTROL_COMMAND_TYPE_SET_VALVE:
        if ((gControlCommandHasValveCache != 0U) &&
            (ControlCommand_IsSameValve(&gControlCommandValveCache, command) != 0U))
        {
            return ControlCommand_RecordDuplicate(command);
        }
        return ControlCommand_AcceptValve(command);

    default:
        ControlCommand_RecordReject(command,
                                    CONTROL_COMMAND_REJECT_UNKNOWN_TYPE);
        return CONTROL_COMMAND_SUBMIT_REJECTED;
    }
}

/**
 * @brief 初始化统一命令调度层。
 * @param 无。
 * @return 无。
 * @note 仅清空影子槽和统计，不触发任何控制动作。
 */
void ControlCommand_Init(void)
{
    gControlCommandHasActionPending = 0U;
    gControlCommandHasTargetCache = 0U;
    gControlCommandHasFanCache = 0U;
    gControlCommandHasValveCache = 0U;
    ControlCommand_ClearCommand(&gControlCommandActionPending);
    ControlCommand_ClearCommand(&gControlCommandTargetCache);
    ControlCommand_ClearCommand(&gControlCommandFanCache);
    ControlCommand_ClearCommand(&gControlCommandValveCache);
    ControlCommand_ClearCommand(&gControlCommandLastSubmitted);
    ControlCommand_ClearCommand(&gControlCommandLastAccepted);
    ControlCommand_ClearCommand(&gControlCommandLastRejected);
    ControlCommand_ClearCommand(&gControlCommandLastDuplicate);
    gControlCommandLastRejectReason = CONTROL_COMMAND_REJECT_NONE;
    gControlCommandSubmitCount = 0U;
    gControlCommandAcceptedCount = 0U;
    gControlCommandRejectedCount = 0U;
    gControlCommandDuplicateCount = 0U;
    gControlCommandConsumedCount = 0U;
    gControlCommandSequence = 0U;
}

/**
 * @brief 提交一条统一控制命令。
 * @param command 待提交命令指针。
 * @return 接受、拒绝或去重结果。
 * @note 当前只做影子记录；协议 ACK/异常响应不依赖本函数结果。
 */
ControlCommandSubmitResult ControlCommand_Submit(const ControlCommand *command)
{
    gControlCommandSubmitCount++;

    if (command == (const ControlCommand *)0)
    {
        ControlCommand_RecordReject((const ControlCommand *)0,
                                    CONTROL_COMMAND_REJECT_NULL_POINTER);
        return CONTROL_COMMAND_SUBMIT_REJECTED;
    }

    gControlCommandLastSubmitted = *command;

    if (ControlCommand_IsActionType(command->type) != 0U)
    {
        return ControlCommand_SubmitAction(command);
    }

    if (ControlCommand_IsParameterType(command->type) != 0U)
    {
        return ControlCommand_SubmitParameter(command);
    }

    ControlCommand_RecordReject(command,
                                CONTROL_COMMAND_REJECT_UNKNOWN_TYPE);
    return CONTROL_COMMAND_SUBMIT_REJECTED;
}

/**
 * @brief 查看当前动作槽命令但不清除。
 * @param command 输出参数。
 * @return 1 表示存在待处理动作命令，0 表示没有或参数无效。
 */
uint8_t ControlCommand_Peek(ControlCommand *command)
{
    if ((command == (ControlCommand *)0) || (gControlCommandHasActionPending == 0U))
    {
        return 0U;
    }

    *command = gControlCommandActionPending;
    return 1U;
}

/**
 * @brief 消费当前动作槽命令。
 * @param command 输出参数，可为空。
 * @return 1 表示成功消费，0 表示没有待处理动作命令。
 * @note 消费只清动作槽，不清参数槽；参数槽保存最新设置值。
 */
uint8_t ControlCommand_Consume(ControlCommand *command)
{
    if (gControlCommandHasActionPending == 0U)
    {
        return 0U;
    }

    if (command != (ControlCommand *)0)
    {
        *command = gControlCommandActionPending;
    }

    ControlCommand_ClearCommand(&gControlCommandActionPending);
    gControlCommandHasActionPending = 0U;
    gControlCommandConsumedCount++;
    return 1U;
}

/**
 * @brief 获取命令调度层诊断快照。
 * @param snapshot 输出参数。
 * @return 无。
 * @note 兼容旧字段的 hasPending/pendingCommand 映射到动作槽。
 */
void ControlCommand_GetSnapshot(ControlCommandSnapshot *snapshot)
{
    if (snapshot == (ControlCommandSnapshot *)0)
    {
        return;
    }

    snapshot->hasPending = gControlCommandHasActionPending;
    snapshot->pendingCommand = gControlCommandActionPending;
    snapshot->hasActionPending = gControlCommandHasActionPending;
    snapshot->actionCommand = gControlCommandActionPending;
    snapshot->hasTargetCache = gControlCommandHasTargetCache;
    snapshot->targetCommand = gControlCommandTargetCache;
    snapshot->hasFanCache = gControlCommandHasFanCache;
    snapshot->fanCommand = gControlCommandFanCache;
    snapshot->hasValveCache = gControlCommandHasValveCache;
    snapshot->valveCommand = gControlCommandValveCache;
    snapshot->lastSubmittedCommand = gControlCommandLastSubmitted;
    snapshot->lastAcceptedCommand = gControlCommandLastAccepted;
    snapshot->lastRejectedCommand = gControlCommandLastRejected;
    snapshot->lastDuplicateCommand = gControlCommandLastDuplicate;
    snapshot->lastRejectedReason = gControlCommandLastRejectReason;
    snapshot->submitCount = gControlCommandSubmitCount;
    snapshot->acceptedCount = gControlCommandAcceptedCount;
    snapshot->rejectedCount = gControlCommandRejectedCount;
    snapshot->duplicateCount = gControlCommandDuplicateCount;
    snapshot->consumedCount = gControlCommandConsumedCount;
}
