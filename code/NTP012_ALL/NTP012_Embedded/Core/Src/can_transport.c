/**
 * @file can_transport.c
 * @brief CAN1 传输自检实现。
 *
 * 功能范围：
 * 1. 初始化 CAN1、配置全接收过滤器、打开 FIFO1 接收中断。
 * 2. 在回调里统计接收帧和错误计数。
 * 3. 在主循环里低频输出 SWO 诊断日志。
 *
 * 非功能范围：
 * 1. 不解析旧 host/ecu/bms 协议。
 * 2. 不改系统状态机，不改 DCDC 目标参数。
 *
 * 入口关系：
 * `main.c` 调用 `CanTransportInit()`，主循环调用 `CanTransportTask()`，
 * HAL 在 CAN1 FIFO1 中断中调用 `HAL_CAN_RxFifo1MsgPendingCallback()`。
 */

#include "can_transport.h"

#include "can.h"
#include "can_protocol.h"
#include "control_command.h"
#include "control_limits.h"
#include "swo_log.h"
#include "stm32f4xx_hal.h"

/** CAN 过滤器 bank：CAN1 使用 bank0。 */
#define CAN_TRANSPORT_FILTER_BANK 0U
/** CAN1/CAN2 共享过滤器时的分界 bank。 */
#define CAN_TRANSPORT_SLAVE_FILTER_BANK 14U
/** CAN RX 中断优先级，保持低于控制关键中断。 */
#define CAN_TRANSPORT_RX_IRQ_PRIORITY 5U
/** CAN RX 中断子优先级。 */
#define CAN_TRANSPORT_RX_IRQ_SUB_PRIORITY 0U
/** 初始化失败日志码：过滤器配置失败。 */
#define CAN_TRANSPORT_INIT_FAIL_FILTER 1U
/** 初始化失败日志码：CAN 启动失败。 */
#define CAN_TRANSPORT_INIT_FAIL_START 2U
/** 初始化失败日志码：RX 通知打开失败。 */
#define CAN_TRANSPORT_INIT_FAIL_NOTIFY 3U
/** CAN 统计日志输出周期（毫秒）。 */
#define CAN_TRANSPORT_LOG_INTERVAL_MS 1000U
/** CAN 协议解析日志最小间隔，避免 CANoe 周期帧导致 SWO 刷屏。 */
#define CAN_TRANSPORT_DECODE_LOG_INTERVAL_MS 500U
/** CAN 影子命令提交开关：默认跟随 CAN/SWO 验证阶段，关闭时只解析和打印。 */
#ifndef CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE
#define CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE SWO_LOG_CAN_ENABLE
#endif
/** DC1_RxMsg1 运行停止模式：0 表示本帧不提交开停机命令，只保留目标值验证。 */
#define CAN_TRANSPORT_DC1_RUN_STOP_NONE 0U
/** DC1_RxMsg1 运行停止模式：1 按当前联调约定映射为开机影子命令。 */
#define CAN_TRANSPORT_DC1_RUN_STOP_START 1U
/** DC1_RxMsg1 运行停止模式：2 按当前联调约定映射为停机影子命令。 */
#define CAN_TRANSPORT_DC1_RUN_STOP_STOP 2U
/** CAN 目标电压/电流按 0.1 单位传输，SWO 人读日志除以 10 显示 V/A 整数。 */
#define CAN_TRANSPORT_VALUE_SCALE_10X 10U

/** CAN 接收统计，回调中更新，主循环读取。 */
static volatile CanTransportStats gCanTransportStats = {0U};
/** CAN 最新待解析帧，中断中写入，主循环中取出。 */
static volatile CanProtocolFrame gCanTransportPendingFrame = {0U};
/** CAN 待解析帧有效标志，1 表示主循环还没有处理。 */
static volatile uint8_t gCanTransportPendingFrameValid = 0U;
/** CAN 接收序号，每收到一帧递增，用于 SWO 对比解析日志和接收计数。 */
static volatile uint32_t gCanTransportRxSequence = 0U;
/** 上次输出 CAN 日志的 tick。 */
static uint32_t gCanTransportLastLogTickMs = 0U;
/** 上次输出时的接收计数，用于抑制无变化刷屏。 */
static uint32_t gCanTransportLastLogRxCount = 0U;
/** 上一次输出 CAN 解析日志的 tick，用于限制 SWO 打印频率。 */
static uint32_t gCanTransportLastDecodeLogTickMs = 0U;

/**
 * @brief 配置 CAN1 为全接收过滤器。
 * @param 无。
 * @return HAL_StatusTypeDef HAL 返回值。
 * @note 自检阶段先放开过滤，先确认链路通，再逐步收敛到业务 ID。
 */
static HAL_StatusTypeDef CanTransportConfigureAcceptAllFilter(void)
{
    CAN_FilterTypeDef filterConfig = {0};

    filterConfig.FilterBank = CAN_TRANSPORT_FILTER_BANK;
    filterConfig.FilterMode = CAN_FILTERMODE_IDMASK;
    filterConfig.FilterScale = CAN_FILTERSCALE_32BIT;
    filterConfig.FilterIdHigh = 0U;
    filterConfig.FilterIdLow = 0U;
    filterConfig.FilterMaskIdHigh = 0U;
    filterConfig.FilterMaskIdLow = 0U;
    filterConfig.FilterFIFOAssignment = CAN_FILTER_FIFO1;
    filterConfig.FilterActivation = CAN_FILTER_ENABLE;
    filterConfig.SlaveStartFilterBank = CAN_TRANSPORT_SLAVE_FILTER_BANK;

    return HAL_CAN_ConfigFilter(&hcan1, &filterConfig);
}

/**
 * @brief 在中断中缓存最新 CAN 帧。
 * @param rxHeader 输入参数，HAL CAN 接收头。
 * @param rxData 输入参数，HAL CAN 接收数据区，长度按 DLC 截断到 8 字节。
 * @return 无。
 * @note 这里只复制原始帧并置位标志，不做协议解析，避免 CAN 中断路径变重。
 */
static void CanTransportCacheRxFrame(const CAN_RxHeaderTypeDef *rxHeader,
                                     const uint8_t *rxData)
{
    uint8_t dataLen = 0U;
    uint8_t index = 0U;

    if ((rxHeader == (const CAN_RxHeaderTypeDef *)0) ||
        (rxData == (const uint8_t *)0))
    {
        return;
    }

    if (rxHeader->DLC > CAN_PROTOCOL_DATA_LEN)
    {
        dataLen = CAN_PROTOCOL_DATA_LEN;
    }
    else
    {
        dataLen = (uint8_t)rxHeader->DLC;
    }

    gCanTransportPendingFrame.id =
        (rxHeader->IDE == CAN_ID_EXT) ? rxHeader->ExtId : rxHeader->StdId;
    gCanTransportPendingFrame.dlc = dataLen;
    gCanTransportPendingFrame.isExtended =
        (rxHeader->IDE == CAN_ID_EXT) ? 1U : 0U;

    /* 固定复制 8 字节，不足 DLC 的位置清零，避免上一次帧数据残留。 */
    for (index = 0U; index < CAN_PROTOCOL_DATA_LEN; index++)
    {
        if (index < dataLen)
        {
            gCanTransportPendingFrame.data[index] = rxData[index];
        }
        else
        {
            gCanTransportPendingFrame.data[index] = 0U;
        }
    }

    gCanTransportRxSequence++;
    gCanTransportPendingFrameValid = 1U;
}

/**
 * @brief 从中断缓存中取出一帧待解析 CAN 数据。
 * @param frame 输出参数，保存 CAN 帧快照。
 * @param sequence 输出参数，保存该帧对应的接收序号。
 * @return 1 表示取到新帧，0 表示无新帧或参数无效。
 * @note 复制过程使用很短的关中断临界区，保证 ID/DLC/Data 来自同一帧。
 */
static uint8_t CanTransportTakePendingFrame(CanProtocolFrame *frame,
                                            uint32_t *sequence)
{
    uint8_t index = 0U;

    if ((frame == (CanProtocolFrame *)0) || (sequence == (uint32_t *)0))
    {
        return 0U;
    }

    __disable_irq();
    if (gCanTransportPendingFrameValid == 0U)
    {
        __enable_irq();
        return 0U;
    }

    frame->id = gCanTransportPendingFrame.id;
    frame->dlc = gCanTransportPendingFrame.dlc;
    frame->isExtended = gCanTransportPendingFrame.isExtended;
    for (index = 0U; index < CAN_PROTOCOL_DATA_LEN; index++)
    {
        frame->data[index] = gCanTransportPendingFrame.data[index];
    }
    *sequence = gCanTransportRxSequence;
    gCanTransportPendingFrameValid = 0U;
    __enable_irq();

    return 1U;
}

/**
 * @brief 输出 DC1_RxMsg1 的解析结果。
 * @param dc1 输入参数，DC1_RxMsg1 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 分两行输出，第一行看模式，第二行直接看 V/A 整数，便于现场确认 48V/10A。
 */
static void CanTransportLogDc1RxMsg1(const CanProtocolDc1RxMsg1 *dc1,
                                     uint32_t sequence)
{
    if (dc1 == (const CanProtocolDc1RxMsg1 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "dc1_mode",
                 (uint32_t)dc1->runStopMode,
                 (uint32_t)dc1->controlMode,
                 sequence);
    SWO_LogEvent("CAN", "dc1_set",
                 ((uint32_t)dc1->voltageSet10x / CAN_TRANSPORT_VALUE_SCALE_10X),
                 ((uint32_t)dc1->currentSet10x / CAN_TRANSPORT_VALUE_SCALE_10X),
                 sequence);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 DC1_TxMsg2 的解析结果。
 * @param dc1 输入参数，DC1_TxMsg2 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 只打印 DCDC 故障等级和故障码原始值，不在 CAN 层解释故障语义。
 */
static void CanTransportLogDc1TxMsg2(const CanProtocolDc1TxMsg2 *dc1,
                                     uint32_t sequence)
{
    if (dc1 == (const CanProtocolDc1TxMsg2 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "dc1_tx2",
                 (uint32_t)dc1->faultLevel,
                 (uint32_t)dc1->faultCode,
                 sequence);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 DC1_TxMsg1 的解析结果。
 * @param dc1 输入参数，DC1_TxMsg1 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 分电压和电流两行输出，字段单位保持 0.1，便于和 CANoe 物理值对照。
 */
static void CanTransportLogDc1TxMsg1(const CanProtocolDc1TxMsg1 *dc1,
                                     uint32_t sequence)
{
    if (dc1 == (const CanProtocolDc1TxMsg1 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "dc1_tx1_v",
                 (uint32_t)dc1->outputVoltage10x,
                 (uint32_t)dc1->inputVoltage10x,
                 sequence);
    SWO_LogEvent("CAN", "dc1_tx1_c",
                 (uint32_t)dc1->outputCurrent10x,
                 (uint32_t)dc1->inputCurrent10x,
                 sequence);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 FCU_CTRL2 的解析结果。
 * @param ctrl 输入参数，FCU_CTRL2 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 当前只做诊断打印，不执行阀、风扇或 DCDC 控制。
 */
static void CanTransportLogFcuCtrl2(const CanProtocolFcuCtrl2 *ctrl,
                                    uint32_t sequence)
{
    if (ctrl == (const CanProtocolFcuCtrl2 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "fcu_ctrl2_a",
                 (uint32_t)ctrl->dcCurrentRequest,
                 (uint32_t)ctrl->h2InEnable,
                 (uint32_t)ctrl->h2OutMode);
    SWO_LogEvent("CAN", "fcu_ctrl2_b",
                 (uint32_t)ctrl->dcEnable,
                 (uint32_t)ctrl->fanPwmRequest,
                 sequence);
    SWO_LogEvent("CAN", "fcu_ctrl2_pi",
                 (uint32_t)ctrl->kp,
                 (uint32_t)ctrl->ki,
                 sequence);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 FCU_STS3 的解析结果。
 * @param sts 输入参数，FCU_STS3 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 字段多数是状态或预留量，先按原始整数打印，后续确认语义后再映射 UI。
 */
static void CanTransportLogFcuSts3(const CanProtocolFcuSts3 *sts,
                                   uint32_t sequence)
{
    if (sts == (const CanProtocolFcuSts3 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "fcu_sts3_a",
                 (uint32_t)sts->subState,
                 (uint32_t)sts->dcState,
                 (uint32_t)sts->dcCurrentSet);
    SWO_LogEvent("CAN", "fcu_sts3_b",
                 (uint32_t)sts->ad1,
                 (uint32_t)sts->tr,
                 (uint32_t)sts->ad2);
    SWO_LogEvent("CAN", "fcu_sts3_seq",
                 sequence,
                 0U,
                 0U);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 FCU_Sts2 的解析结果。
 * @param sts 输入参数，FCU_Sts2 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 电压、电流均按 0.1 单位输出，便于和 CANoe 物理值对照。
 */
static void CanTransportLogFcuSts2(const CanProtocolFcuSts2 *sts,
                                   uint32_t sequence)
{
    if (sts == (const CanProtocolFcuSts2 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "fcu_sts2_v",
                 (uint32_t)sts->fckVoltageOut10x,
                 (uint32_t)sts->fcsVoltageOut10x,
                 sequence);
    SWO_LogEvent("CAN", "fcu_sts2_c",
                 (uint32_t)sts->fckCurrentOut10x,
                 (uint32_t)sts->fcsCurrentOut10x,
                 sequence);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 FCU_Sts1 的解析结果。
 * @param sts 输入参数，FCU_Sts1 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 温度可能为负数，使用有符号 SWO 打印接口，避免低温时显示成大整数。
 */
static void CanTransportLogFcuSts1(const CanProtocolFcuSts1 *sts,
                                   uint32_t sequence)
{
    if (sts == (const CanProtocolFcuSts1 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "fcu_sts1_a",
                 (uint32_t)sts->status,
                 (uint32_t)sts->faultList,
                 (uint32_t)sts->powerOutW);
    SWO_LogEventI32("CAN", "fcu_sts1_b",
                    (int32_t)sts->fanPwmPct,
                    (int32_t)sts->fckTempC,
                    (int32_t)sts->h2PressureKpa);
    SWO_LogEvent("CAN", "fcu_sts1_life",
                 (uint32_t)sts->life,
                 sequence,
                 0U);
#else
    (void)sequence;
#endif
}

/**
 * @brief 输出 FCU_Ctrl 的解析结果。
 * @param ctrl 输入参数，FCU_Ctrl 解析字段。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 当前只打印控制请求，不执行系统开关机或功率目标动作。
 */
static void CanTransportLogFcuCtrl(const CanProtocolFcuCtrl *ctrl,
                                   uint32_t sequence)
{
    if (ctrl == (const CanProtocolFcuCtrl *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "fcu_ctrl_a",
                 (uint32_t)ctrl->enable,
                 (uint32_t)ctrl->powerRequestW,
                 (uint32_t)ctrl->mode);
    SWO_LogEvent("CAN", "fcu_ctrl_b",
                 (uint32_t)ctrl->voltageRequestV,
                 (uint32_t)ctrl->life,
                 sequence);
#else
    (void)sequence;
#endif
}

/**
 * @brief 按消息类型输出 CAN 解析结果。
 * @param decoded 输入参数，CAN 协议解析结果。
 * @param sequence 输入参数，接收序号，用于和 rx_stat 日志对齐。
 * @return 无。
 * @note 该函数只做 SWO 诊断输出，不产生任何控制副作用。
 */
static void CanTransportLogDecodedMessage(const CanProtocolDecodedMessage *decoded,
                                          uint32_t sequence)
{
    if (decoded == (const CanProtocolDecodedMessage *)0)
    {
        return;
    }

    switch (decoded->messageType)
    {
    case CAN_PROTOCOL_MESSAGE_DC1_TXMSG2:
        CanTransportLogDc1TxMsg2(&decoded->dc1TxMsg2, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_DC1_TXMSG1:
        CanTransportLogDc1TxMsg1(&decoded->dc1TxMsg1, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_DC1_RXMSG1:
        CanTransportLogDc1RxMsg1(&decoded->dc1RxMsg1, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_FCU_CTRL2:
        CanTransportLogFcuCtrl2(&decoded->fcuCtrl2, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_FCU_STS3:
        CanTransportLogFcuSts3(&decoded->fcuSts3, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_FCU_STS2:
        CanTransportLogFcuSts2(&decoded->fcuSts2, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_FCU_STS1:
        CanTransportLogFcuSts1(&decoded->fcuSts1, sequence);
        break;
    case CAN_PROTOCOL_MESSAGE_FCU_CTRL:
        CanTransportLogFcuCtrl(&decoded->fcuCtrl, sequence);
        break;
    default:
        /* 未知消息不打印解析字段，避免把链路统计误当业务解析。 */
        break;
    }
}

/**
 * @brief 影子提交 DC1_RxMsg1 的 SET_TARGET 命令。
 * @param dc1 输入参数，DC1_RxMsg1 解析字段。
 * @param sequence 输入参数，CAN 接收序号，用于 SWO 对齐提交结果。
 * @return 无。
 * @note 第一阶段只调用统一命令入口做影子记录，不调用 DCDC_SetTargets，不改状态机。
 */
static void CanTransportSubmitDc1TargetShadow(const CanProtocolDc1RxMsg1 *dc1,
                                              uint32_t sequence)
{
#if (CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE != 0U)
    ControlCommand command = {
        CONTROL_COMMAND_TYPE_SET_TARGET,
        CONTROL_COMMAND_SOURCE_CAN,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U
    };
    ControlCommandSubmitResult submitResult = CONTROL_COMMAND_SUBMIT_REJECTED;
    uint16_t inputVoltage10x = 0U;
    ControlLimitResult limitResult = CONTROL_LIMIT_RESULT_OK;

    if (dc1 == (const CanProtocolDc1RxMsg1 *)0)
    {
        return;
    }

    inputVoltage10x = ControlLimits_GetDcdcInputVoltage10x();
    limitResult = ControlLimits_CheckDcdcTargetByInput10x(inputVoltage10x,
                                                          dc1->voltageSet10x,
                                                          dc1->currentSet10x);
    if (limitResult != CONTROL_LIMIT_RESULT_OK)
    {
#if (SWO_LOG_CAN_ENABLE != 0U)
        /* 参数超出共用限制时只记录，不提交，避免无效目标污染命令入口。
         * a 输出限制失败原因，b 输出当前输入电压，c 输出 CAN 接收序号。 */
        SWO_LogEvent("CAN",
                     "dc1_range",
                     (uint32_t)limitResult,
                     (uint32_t)inputVoltage10x,
                     sequence);
#endif
        return;
    }

    command.timestampMs = HAL_GetTick();
    command.targetVoltage10x = dc1->voltageSet10x;
    command.inputCurrent10x = dc1->currentSet10x;
    submitResult = ControlCommand_Submit(&command);

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN",
                 "dc1_submit",
                 (uint32_t)submitResult,
                 ((uint32_t)dc1->voltageSet10x / CAN_TRANSPORT_VALUE_SCALE_10X),
                 ((uint32_t)dc1->currentSet10x / CAN_TRANSPORT_VALUE_SCALE_10X));
#endif
#else
    (void)dc1;
    (void)sequence;
#endif
}

/**
 * @brief 将 DC1_RxMsg1 的运行停止模式映射为统一控制命令类型。
 * @param runStopMode CAN 报文中的 DCRunStopMode 原始值。
 * @return 对应的统一命令类型；无动作或未知值返回 CONTROL_COMMAND_TYPE_NONE。
 * @note DBC 目前没有值表，先按 CANoe 联调约定只支持 1=开机、2=停机，避免误把其它值当成控制动作。
 */
static ControlCommandType CanTransportMapDc1RunStopMode(uint8_t runStopMode)
{
    switch (runStopMode)
    {
    case CAN_TRANSPORT_DC1_RUN_STOP_START:
        return CONTROL_COMMAND_TYPE_START;

    case CAN_TRANSPORT_DC1_RUN_STOP_STOP:
        return CONTROL_COMMAND_TYPE_STOP;

    case CAN_TRANSPORT_DC1_RUN_STOP_NONE:
    default:
        return CONTROL_COMMAND_TYPE_NONE;
    }
}

/**
 * @brief 影子提交 DC1_RxMsg1 的开机/停机命令。
 * @param dc1 输入参数，DC1_RxMsg1 解析字段。
 * @param sequence 输入参数，CAN 接收序号，用于 SWO 对齐提交结果。
 * @return 无。
 * @note 当前只提交到 control_command 做诊断，不调用状态机，不改变实际开关机状态。
 */
static void CanTransportSubmitDc1RunStopShadow(const CanProtocolDc1RxMsg1 *dc1,
                                               uint32_t sequence)
{
#if (CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE != 0U)
    ControlCommand command = {
        CONTROL_COMMAND_TYPE_NONE,
        CONTROL_COMMAND_SOURCE_CAN,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U
    };
    ControlCommandSubmitResult submitResult = CONTROL_COMMAND_SUBMIT_REJECTED;

    if (dc1 == (const CanProtocolDc1RxMsg1 *)0)
    {
        return;
    }

    command.type = CanTransportMapDc1RunStopMode(dc1->runStopMode);
    if (command.type == CONTROL_COMMAND_TYPE_NONE)
    {
        /* 0 或未知模式只表示没有开停机动作，目标电压/电流仍由 SET_TARGET 影子链路验证。 */
        return;
    }

    command.timestampMs = HAL_GetTick();
    submitResult = ControlCommand_Submit(&command);

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN",
                 "dc1_cmd",
                 (uint32_t)submitResult,
                 (uint32_t)command.type,
                 sequence);
#endif
#else
    (void)dc1;
    (void)sequence;
#endif
}

/**
 * @brief 处理主循环中的 CAN 协议解析。
 * @param nowMs 当前毫秒 tick。
 * @return 无。
 * @note 解析只在主循环执行；当前只做影子提交，不触发任何控制动作。
 */
static void CanTransportProcessProtocol(uint32_t nowMs)
{
    CanProtocolFrame frame = {0U};
    CanProtocolDecodedMessage decoded = {0};
    uint32_t sequence = 0U;

    if (CanTransportTakePendingFrame(&frame, &sequence) == 0U)
    {
        return;
    }

    if (CanProtocolDecodeFrame(&frame, &decoded) == 0U)
    {
        return;
    }

    if ((gCanTransportLastDecodeLogTickMs != 0U) &&
        ((nowMs - gCanTransportLastDecodeLogTickMs) <
         CAN_TRANSPORT_DECODE_LOG_INTERVAL_MS))
    {
        /* CANoe 周期帧可能很密，解析成功但日志限频，避免影响其它 SWO 诊断。 */
        return;
    }
    gCanTransportLastDecodeLogTickMs = nowMs;

    CanTransportLogDecodedMessage(&decoded, sequence);

    if (decoded.messageType == CAN_PROTOCOL_MESSAGE_DC1_RXMSG1)
    {
        CanTransportSubmitDc1TargetShadow(&decoded.dc1RxMsg1, sequence);
        CanTransportSubmitDc1RunStopShadow(&decoded.dc1RxMsg1, sequence);
    }
}

/**
 * @brief 初始化 CAN 传输自检。
 * @param 无。
 * @return 无。
 * @note 失败时直接返回，不阻塞主流程。
 */
void CanTransportInit(void)
{
    MX_CAN1_Init();

    if (CanTransportConfigureAcceptAllFilter() != HAL_OK)
    {
#if (SWO_LOG_CAN_ENABLE != 0U)
        SWO_LogEvent("CAN", "init_fail", CAN_TRANSPORT_INIT_FAIL_FILTER, 0U, 0U);
#endif
        return;
    }

    if (HAL_CAN_Start(&hcan1) != HAL_OK)
    {
#if (SWO_LOG_CAN_ENABLE != 0U)
        SWO_LogEvent("CAN", "init_fail", CAN_TRANSPORT_INIT_FAIL_START, 0U, 0U);
#endif
        return;
    }

    /* 只打开 FIFO1 接收通知，避免引入无关中断源。 */
    if (HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO1_MSG_PENDING) != HAL_OK)
    {
#if (SWO_LOG_CAN_ENABLE != 0U)
        SWO_LogEvent("CAN", "init_fail", CAN_TRANSPORT_INIT_FAIL_NOTIFY, 0U, 0U);
#endif
        return;
    }

    HAL_NVIC_SetPriority(CAN1_RX1_IRQn,
                         CAN_TRANSPORT_RX_IRQ_PRIORITY,
                         CAN_TRANSPORT_RX_IRQ_SUB_PRIORITY);
    HAL_NVIC_EnableIRQ(CAN1_RX1_IRQn);

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "init_ok", 125000U, 0U, 0U);
#endif
}

/**
 * @brief CAN 传输层周期任务。
 * @param nowMs 当前毫秒 tick。
 * @return 无。
 * @note 主循环中完成协议解析和低频统计日志，中断回调只负责缓存原始帧。
 */
void CanTransportTask(uint32_t nowMs)
{
    CanTransportProcessProtocol(nowMs);

#if (SWO_LOG_CAN_ENABLE != 0U)
    CanTransportStats stats = {0};

    if ((nowMs - gCanTransportLastLogTickMs) < CAN_TRANSPORT_LOG_INTERVAL_MS)
    {
        return;
    }

    gCanTransportLastLogTickMs = nowMs;
    CanTransportGetStats(&stats);

    if (stats.rxCount != gCanTransportLastLogRxCount)
    {
        gCanTransportLastLogRxCount = stats.rxCount;
        SWO_LogEvent("CAN", "rx_stat", stats.rxCount, stats.lastRxId, (uint32_t)stats.lastRxDlc);
    }
#endif
}

/**
 * @brief 读取 CAN 接收统计快照。
 * @param stats 输出参数。
 * @return 无。
 * @note 允许极小概率读到非原子快照，仅用于诊断显示可接受。
 */
void CanTransportGetStats(CanTransportStats *stats)
{
    if (stats == (CanTransportStats *)0)
    {
        return;
    }

    stats->rxCount = gCanTransportStats.rxCount;
    stats->rxErrorCount = gCanTransportStats.rxErrorCount;
    stats->lastRxId = gCanTransportStats.lastRxId;
    stats->lastRxDlc = gCanTransportStats.lastRxDlc;
    stats->lastRxIde = gCanTransportStats.lastRxIde;
}

/**
 * @brief CAN1 FIFO1 消息挂起回调。
 * @param hcan HAL CAN 句柄。
 * @return 无。
 * @note 回调里只做收帧与统计，不做业务逻辑，避免中断路径膨胀。
 */
void HAL_CAN_RxFifo1MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef rxHeader = {0};
    uint8_t rxData[CAN_TRANSPORT_RX_DATA_LEN] = {0U};
    uint8_t rxDlc = 0U;

    if (hcan != &hcan1)
    {
        return;
    }

    /* 连续取空 FIFO1，避免高频发帧时积压。 */
    while (HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO1) > 0U)
    {
        if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO1, &rxHeader, rxData) != HAL_OK)
        {
            gCanTransportStats.rxErrorCount++;
            break;
        }

        gCanTransportStats.rxCount++;
        if (rxHeader.DLC > CAN_TRANSPORT_RX_DATA_LEN)
        {
            rxDlc = CAN_TRANSPORT_RX_DATA_LEN;
        }
        else
        {
            rxDlc = (uint8_t)rxHeader.DLC;
        }

        gCanTransportStats.lastRxDlc = rxDlc;
        gCanTransportStats.lastRxIde = rxHeader.IDE;

        if (rxHeader.IDE == CAN_ID_EXT)
        {
            gCanTransportStats.lastRxId = rxHeader.ExtId;
        }
        else
        {
            gCanTransportStats.lastRxId = rxHeader.StdId;
        }

        /* 中断里只缓存原始帧，真正的 DBC 字段解析放到主循环任务中执行。 */
        CanTransportCacheRxFrame(&rxHeader, rxData);
    }
}
