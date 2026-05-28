#ifndef CONTROL_COMMAND_H
#define CONTROL_COMMAND_H

/**
 * @file control_command.h
 * @brief 统一控制命令影子调度接口。
 *
 * 本模块把 Modbus、CAN 和后续 4G 等协议解析结果统一保存为控制命令。
 * 当前阶段只做影子记录、分槽缓存和去重诊断，不直接驱动状态机、DCDC、阀或风扇。
 *
 * 典型调用关系：
 * 1. main.c 初始化阶段调用 ControlCommand_Init()。
 * 2. Modbus/CAN 协议解析成功后调用 ControlCommand_Submit()。
 * 3. 当前阶段通过 SWO/UI 观察命令是否被接受、去重或拒绝。
 * 4. 后续状态机切换到统一入口后，再调用 ControlCommand_Peek()/ControlCommand_Consume()。
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 控制命令类型。
 *
 * 命令类型只表达上位请求是什么，不表达当前系统状态下是否允许真正执行。
 */
typedef enum
{
    CONTROL_COMMAND_TYPE_NONE = 0U,       /* 无命令或未知命令。 */
    CONTROL_COMMAND_TYPE_START = 1U,      /* 请求开机。 */
    CONTROL_COMMAND_TYPE_STOP = 2U,       /* 请求关机。 */
    CONTROL_COMMAND_TYPE_RESET = 3U,      /* 请求复位。 */
    CONTROL_COMMAND_TYPE_ESTOP = 4U,      /* 请求急停。 */
    CONTROL_COMMAND_TYPE_SET_TARGET = 5U, /* 请求设置 DCDC 目标输出电压和输入限流。 */
    CONTROL_COMMAND_TYPE_SET_FAN = 6U,    /* 请求设置风扇调试占空比。 */
    CONTROL_COMMAND_TYPE_SET_VALVE = 7U   /* 请求设置阀调试输出。 */
} ControlCommandType;

/**
 * @brief 控制命令来源。
 *
 * 来源只用于诊断和仲裁，不应让状态机因为来源不同而执行不同动作。
 */
typedef enum
{
    CONTROL_COMMAND_SOURCE_UNKNOWN = 0U, /* 未知来源。 */
    CONTROL_COMMAND_SOURCE_MODBUS = 1U,  /* Modbus RTU/RS485 来源。 */
    CONTROL_COMMAND_SOURCE_CAN = 2U,     /* CAN 来源。 */
    CONTROL_COMMAND_SOURCE_LOCAL = 3U    /* 本地测试或内部来源。 */
} ControlCommandSource;

/**
 * @brief 命令提交结果。
 *
 * 返回值用于协议层打印或诊断，不改变原协议 ACK/异常响应语义。
 */
typedef enum
{
    CONTROL_COMMAND_SUBMIT_REJECTED = 0U,  /* 命令未被调度层接受。 */
    CONTROL_COMMAND_SUBMIT_ACCEPTED = 1U,  /* 命令已更新到对应影子槽。 */
    CONTROL_COMMAND_SUBMIT_DUPLICATE = 2U  /* 命令与现有影子槽一致，已被去重。 */
} ControlCommandSubmitResult;

/**
 * @brief 命令拒绝原因。
 *
 * 用于 SWO/UI 诊断，帮助区分没有收到命令、收到但非法、收到但优先级不允许。
 */
typedef enum
{
    CONTROL_COMMAND_REJECT_NONE = 0U,          /* 没有拒绝。 */
    CONTROL_COMMAND_REJECT_NULL_POINTER = 1U,  /* 入参为空。 */
    CONTROL_COMMAND_REJECT_UNKNOWN_TYPE = 2U,  /* 命令类型未知。 */
    CONTROL_COMMAND_REJECT_LOWER_PRIORITY = 3U /* 动作槽中已有更高优先级命令。 */
} ControlCommandRejectReason;

/**
 * @brief 阀命令位掩码。
 *
 * SET_VALVE 可以只更新进氢阀或排气阀，也可以一次更新两个阀。
 */
typedef enum
{
    CONTROL_COMMAND_VALVE_MASK_INLET = 0x01U, /* bit0 表示进氢阀参数有效。 */
    CONTROL_COMMAND_VALVE_MASK_PURGE = 0x02U  /* bit1 表示排气阀参数有效。 */
} ControlCommandValveMask;

/**
 * @brief 统一控制命令结构体。
 *
 * 所有参数保留协议寄存器原始单位，便于 UI/SWO 与总线报文直接对照。
 */
typedef struct
{
    ControlCommandType type;     /* 命令类型。 */
    ControlCommandSource source; /* 命令来源。 */
    uint32_t timestampMs;        /* 提交时刻，单位 ms。 */
    uint32_t sequence;           /* 调度层分配的接受序号。 */
    uint16_t targetVoltage10x;   /* SET_TARGET 目标输出电压，单位 0.1V。 */
    uint16_t inputCurrent10x;    /* SET_TARGET 输入电流限制，单位 0.1A。 */
    uint16_t fanDutyPercent;     /* SET_FAN 风扇占空比，单位百分比。 */
    uint16_t valveMask;          /* SET_VALVE 有效阀位掩码。 */
    uint16_t inletValveOn;       /* SET_VALVE 进氢阀命令，0=关，非 0=开。 */
    uint16_t purgeValveOn;       /* SET_VALVE 排气阀命令，0=关，非 0=开。 */
} ControlCommand;

/**
 * @brief 命令调度层诊断快照。
 *
 * 该结构用于 UI/SWO 观察命令入口是否可信，不参与保护判断。
 */
typedef struct
{
    uint8_t hasPending;                            /* 兼容旧接口：当前动作槽是否有待处理命令。 */
    ControlCommand pendingCommand;                 /* 兼容旧接口：当前动作槽命令快照。 */
    uint8_t hasActionPending;                      /* 动作槽是否有待处理命令。 */
    ControlCommand actionCommand;                  /* 动作槽命令快照，保存 START/STOP/RESET/ESTOP。 */
    uint8_t hasTargetCache;                        /* 目标参数槽是否已有有效缓存。 */
    ControlCommand targetCommand;                  /* 目标参数槽快照，保存目标电压和输入限流。 */
    uint8_t hasFanCache;                           /* 风扇参数槽是否已有有效缓存。 */
    ControlCommand fanCommand;                     /* 风扇参数槽快照。 */
    uint8_t hasValveCache;                         /* 阀参数槽是否已有有效缓存。 */
    ControlCommand valveCommand;                   /* 阀参数槽快照。 */
    ControlCommand lastSubmittedCommand;           /* 最近一次提交的命令。 */
    ControlCommand lastAcceptedCommand;            /* 最近一次被接受的命令。 */
    ControlCommand lastRejectedCommand;            /* 最近一次被拒绝的命令。 */
    ControlCommand lastDuplicateCommand;           /* 最近一次被去重的命令。 */
    ControlCommandRejectReason lastRejectedReason; /* 最近一次拒绝原因。 */
    uint32_t submitCount;                          /* 提交次数。 */
    uint32_t acceptedCount;                        /* 接受次数。 */
    uint32_t rejectedCount;                        /* 拒绝次数。 */
    uint32_t duplicateCount;                       /* 去重次数。 */
    uint32_t consumedCount;                        /* 消费次数，影子阶段预计保持 0。 */
} ControlCommandSnapshot;

/**
 * @brief 初始化统一命令调度层。
 * @param 无。
 * @return 无。
 * @note 上电初始化调用一次；只清空影子槽和统计，不触发任何控制动作。
 */
void ControlCommand_Init(void);

/**
 * @brief 提交一条统一控制命令。
 * @param command 待提交命令指针。
 * @return 接受、拒绝或去重结果。
 * @note 只能在主循环/任务上下文调用，不建议在中断回调里调用。
 */
ControlCommandSubmitResult ControlCommand_Submit(const ControlCommand *command);

/**
 * @brief 查看当前动作槽命令但不清除。
 * @param command 输出参数，保存动作槽命令。
 * @return 1 表示存在待处理动作命令，0 表示没有或参数无效。
 * @note 当前只查看动作槽；参数槽通过快照观察，后续再接执行层接口。
 */
uint8_t ControlCommand_Peek(ControlCommand *command);

/**
 * @brief 消费当前动作槽命令。
 * @param command 输出参数，保存被消费的动作命令；可为空。
 * @return 1 表示成功消费，0 表示没有待处理动作命令。
 * @note 影子阶段主链路暂不调用，后续状态机固定周期消费动作槽时再启用。
 */
uint8_t ControlCommand_Consume(ControlCommand *command);

/**
 * @brief 获取命令调度层诊断快照。
 * @param snapshot 输出参数，保存当前诊断快照。
 * @return 无。
 * @note 空指针时直接返回，避免诊断调用影响主流程。
 */
void ControlCommand_GetSnapshot(ControlCommandSnapshot *snapshot);

#ifdef __cplusplus
}
#endif

#endif /* CONTROL_COMMAND_H */
