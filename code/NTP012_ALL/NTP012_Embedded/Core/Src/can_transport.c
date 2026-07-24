/**
 * @file can_transport.c
 * @brief CAN1 传输、在线控制解析和状态回传实现。
 *
 * 功能范围：
 * 1. 初始化 CAN1、配置全接收过滤器、打开 FIFO1 接收中断。
 * 2. 在回调里统计接收帧和错误计数。
 * 3. 在主循环里解析 CAN 控制帧、提交统一命令，并周期发送状态回传帧。
 *
 * 非功能范围：
 * 1. 不解析旧 host/ecu/bms 协议。
 * 2. 协议层不直接改状态机、DCDC、阀或风扇，只提交统一命令。
 *
 * 入口关系：
 * `main.c` 调用 `CanTransportInit()`，主循环周期调用 `CanTransportTask()`，
 * HAL 在 CAN1 FIFO1 中断中调用 `HAL_CAN_RxFifo1MsgPendingCallback()`。
 */

#include "can_transport.h"

#include "can.h"
#include "can_protocol.h"
#include "control_command.h"
#include "control_limits.h"
#include "System_Data.h"
#include "sys_ctrl.h"
#include "swo_log.h"
#include "stm32f4xx_hal.h"
#include "temperature_control.h"

#include <string.h>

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
/** CAN 统一命令提交开关：默认跟随 CAN/SWO 验证阶段，关闭时只解析和打印。 */
#ifndef CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE
#define CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE SWO_LOG_CAN_ENABLE
#endif
/** DC1_RxMsg1 运行停止模式：0 表示本帧不提交开停机命令，只保留目标值验证。 */
#define CAN_TRANSPORT_DC1_RUN_STOP_NONE 0U
/** DC1_RxMsg1 运行停止模式：1 按当前联调约定映射为开机命令。 */
#define CAN_TRANSPORT_DC1_RUN_STOP_START 1U
/** DC1_RxMsg1 运行停止模式：2 按当前联调约定映射为停机命令。 */
#define CAN_TRANSPORT_DC1_RUN_STOP_STOP 2U
/** CAN 目标电压/电流按 0.1 单位传输，SWO 人读日志除以 10 显示 V/A 整数。 */
#define CAN_TRANSPORT_VALUE_SCALE_10X 10U
/** CAN 状态回传周期，单位 ms；100ms 便于 CANoe 在线观察状态变化。 */
#define CAN_TRANSPORT_STATUS_TX_INTERVAL_MS 100U
/** 两个 0.1 单位相乘换算成功率 W 时的除数。 */
#define CAN_TRANSPORT_POWER_SCALE_10X2 100U
/** FCU_Sts1/FCU_Sts2 状态帧 DLC。 */
#define CAN_TRANSPORT_STATUS_DLC 8U
/** 风扇请求占空比最大值，单位 %。 */
#define CAN_TRANSPORT_FAN_DUTY_MAX_PCT 100U
/** DCDC 故障等级左移位数，对应 DC1_TxMsg2 的高 4 bit。 */
#define CAN_TRANSPORT_DCDC_FAULT_LEVEL_SHIFT 4U
/** DCDC 故障等级掩码，限制在 4 bit 内。 */
#define CAN_TRANSPORT_NIBBLE_MASK 0x0FU
/** DCDC 无故障等级。 */
#define CAN_TRANSPORT_DCDC_FAULT_LEVEL_NORMAL 0U
/** DCDC 有故障等级，当前 DBC 未定义值表，先用 1 表示存在故障。 */
#define CAN_TRANSPORT_DCDC_FAULT_LEVEL_FAULT 1U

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
/** 上次输出时的发送计数，用于抑制无变化刷屏。 */
static uint32_t gCanTransportLastLogTxCount = 0U;
/** 上一次输出 CAN 解析日志的 tick，用于限制 SWO 打印频率。 */
static uint32_t gCanTransportLastDecodeLogTickMs = 0U;
/** 上一次发送状态回传帧的 tick。 */
static uint32_t gCanTransportLastStatusTxTickMs = 0U;
/** 状态回传生命计数，每次发送 FCU_Sts1 后递增。 */
static uint8_t gCanTransportStatusLife = 0U;
/** CAN 发送成功计数，仅用于 SWO 诊断。 */
static uint32_t gCanTransportTxCount = 0U;
/** CAN 发送丢弃计数，邮箱满或 HAL 发送失败时递增。 */
static uint32_t gCanTransportTxDropCount = 0U;
/** CAN 初始化完成标志，只有完整启动成功后才允许发送状态和 ACK。 */
static uint8_t gCanTransportReady = 0U;

/**
 * @brief 将 32 位无符号值限幅到 uint16_t。
 * @param value 待限幅值。
 * @return 不超过 UINT16_MAX 的 16 位值。
 * @note CAN 状态帧里功率等字段只有 16 位，集中限幅避免隐式截断。
 */
static uint16_t CanTransportClampU32ToU16(uint32_t value)
{
    if (value > (uint32_t)UINT16_MAX)
    {
        return UINT16_MAX;
    }

    return (uint16_t)value;
}

/**
 * @brief 将浮点物理量限幅到 uint8_t。
 * @param value 待限幅物理量。
 * @return 0~255 范围内的整数值。
 * @note FCU_Sts1 温度、压力和风扇字段为 8 位，负值按 0 处理。
 */
static uint8_t CanTransportClampFloatToU8(float value)
{
    if (value <= 0.0f)
    {
        return 0U;
    }

    if (value >= (float)UINT8_MAX)
    {
        return UINT8_MAX;
    }

    return (uint8_t)value;
}

/**
 * @brief 按小端格式写入 16 位无符号值。
 * @param data 输出数据区，长度必须不少于 8 字节。
 * @param offset 写入起始字节偏移。
 * @param value 待写入数值。
 * @return 无。
 * @note FCU_Sts1/FCU_Sts2 按当前 DBC 的 Intel 字节序打包。
 */
static void CanTransportPutU16Le(uint8_t *data, uint8_t offset, uint16_t value)
{
    if ((data == (uint8_t *)0) || (offset >= (CAN_TRANSPORT_STATUS_DLC - 1U)))
    {
        return;
    }

    data[offset] = (uint8_t)(value & 0xFFU);
    data[(uint8_t)(offset + 1U)] = (uint8_t)((value >> 8U) & 0xFFU);
}

/**
 * @brief 按大端格式写入 16 位无符号值。
 * @param data 输出数据区，长度必须不少于 8 字节。
 * @param offset 写入起始字节偏移。
 * @param value 待写入数值。
 * @return 无。
 * @note DC1_TxMsg1 在 DBC 中为 Motorola 字节边界布局，发送时按高字节在前打包。
 */
static void CanTransportPutU16Be(uint8_t *data, uint8_t offset, uint16_t value)
{
    if ((data == (uint8_t *)0) || (offset >= (CAN_TRANSPORT_STATUS_DLC - 1U)))
    {
        return;
    }

    data[offset] = (uint8_t)((value >> 8U) & 0xFFU);
    data[(uint8_t)(offset + 1U)] = (uint8_t)(value & 0xFFU);
}

/**
 * @brief 发送一帧 8 字节扩展 CAN 数据帧。
 * @param extId 扩展帧 ID。
 * @param data 8 字节数据区。
 * @return 1U 表示提交到 HAL 发送邮箱成功，0U 表示邮箱满、参数无效或 HAL 失败。
 * @note 本函数不阻塞等待发送完成，避免 CAN 回传影响主循环实时性。
 */
static uint8_t CanTransportSendExtFrame(uint32_t extId, const uint8_t *data)
{
    CAN_TxHeaderTypeDef txHeader = {0};
    uint32_t txMailbox = 0U;

    if ((data == (const uint8_t *)0) || (gCanTransportReady == 0U))
    {
        return 0U;
    }

    if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0U)
    {
        gCanTransportTxDropCount++;
        return 0U;
    }

    txHeader.ExtId = extId;
    txHeader.IDE = CAN_ID_EXT;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = CAN_TRANSPORT_STATUS_DLC;
    txHeader.TransmitGlobalTime = DISABLE;

    if (HAL_CAN_AddTxMessage(&hcan1, &txHeader, (uint8_t *)data, &txMailbox) != HAL_OK)
    {
        gCanTransportTxDropCount++;
        return 0U;
    }

    gCanTransportTxCount++;
    return 1U;
}

/**
 * @brief 发送 FCU_Sts1 系统状态回传帧。
 * @param 无。
 * @return 无。
 * @note 本帧用于 CANoe 观察状态、故障 bit、功率、风扇、温度和进氢压力。
 */
static void CanTransportSendFcuSts1(void)
{
    uint8_t data[CAN_TRANSPORT_STATUS_DLC] = {0U};
    uint32_t powerW = 0U;
    uint8_t tempRaw = 0U;

    powerW = ((uint32_t)BAT_realtimeInfo.DcOutVoltage *
              (uint32_t)BAT_realtimeInfo.DcOutCurrent) /
             CAN_TRANSPORT_POWER_SCALE_10X2;
    tempRaw = CanTransportClampFloatToU8(PileTempC + 40.0f);

    data[0U] = (uint8_t)BAT_realtimeInfo.systemStatus;
    data[1U] = (uint8_t)(g_sys_data.active_fault_bits_low & 0x00FFU);
    CanTransportPutU16Le(data, 2U, CanTransportClampU32ToU16(powerW));
    data[4U] = (FAN_Duty_Data > UINT8_MAX) ? UINT8_MAX : (uint8_t)FAN_Duty_Data;
    data[5U] = tempRaw;
    data[6U] = CanTransportClampFloatToU8(inH2Pressure);
    data[7U] = gCanTransportStatusLife;

    if (CanTransportSendExtFrame(CAN_PROTOCOL_ID_FCU_STS1, data) != 0U)
    {
        /* 生命计数只在成功提交邮箱后递增，便于 CANoe 发现发送丢帧。 */
        gCanTransportStatusLife++;
    }
}

/**
 * @brief 发送 FCU_Sts2 电压电流回传帧。
 * @param 无。
 * @return 无。
 * @note 本帧按 0.1 单位回传电堆输入侧和 DCDC 输出侧电压电流。
 */
static void CanTransportSendFcuSts2(void)
{
    uint8_t data[CAN_TRANSPORT_STATUS_DLC] = {0U};

    CanTransportPutU16Le(data, 0U, BAT_realtimeInfo.OutVoltage);
    CanTransportPutU16Le(data, 2U, BAT_realtimeInfo.OutCurrent);
    CanTransportPutU16Le(data, 4U, BAT_realtimeInfo.DcOutVoltage);
    CanTransportPutU16Le(data, 6U, BAT_realtimeInfo.DcOutCurrent);

    (void)CanTransportSendExtFrame(CAN_PROTOCOL_ID_FCU_STS2, data);
}

/**
 * @brief 发送 DC1_TxMsg1 DCDC 输入输出状态帧。
 * @param 无。
 * @return 无。
 * @note 本帧按 DBC 的 0.1 单位回传 DCDC 输出侧和输入侧电压电流，便于 CANoe 对照 DC1_RxMsg1 目标值。
 */
static void CanTransportSendDc1TxMsg1(void)
{
    uint8_t data[CAN_TRANSPORT_STATUS_DLC] = {0U};

    CanTransportPutU16Be(data, 0U, BAT_realtimeInfo.DcOutVoltage);
    CanTransportPutU16Be(data, 2U, BAT_realtimeInfo.DcOutCurrent);
    CanTransportPutU16Be(data, 4U, BAT_realtimeInfo.OutVoltage);
    CanTransportPutU16Be(data, 6U, BAT_realtimeInfo.OutCurrent);

    (void)CanTransportSendExtFrame(CAN_PROTOCOL_ID_DC1_TXMSG1, data);
}

/**
 * @brief 发送 DC1_TxMsg2 DCDC 故障状态帧。
 * @param 无。
 * @return 无。
 * @note DBC 只有故障等级和原始故障码；当前用 DcErrFlag 非 0 表示存在 DCDC 故障。
 */
static void CanTransportSendDc1TxMsg2(void)
{
    uint8_t data[CAN_TRANSPORT_STATUS_DLC] = {0U};
    uint8_t faultCode = (uint8_t)(BAT_realtimeInfo.DcErrFlag & 0x00FFU);
    uint8_t faultLevel = CAN_TRANSPORT_DCDC_FAULT_LEVEL_NORMAL;

    if (faultCode != 0U)
    {
        /* DBC 未给故障等级值表，先用 1 表示 DCDC 当前有故障，故障语义仍看 faultCode。 */
        faultLevel = CAN_TRANSPORT_DCDC_FAULT_LEVEL_FAULT;
    }

    data[1U] = (uint8_t)((faultLevel & CAN_TRANSPORT_NIBBLE_MASK) <<
                         CAN_TRANSPORT_DCDC_FAULT_LEVEL_SHIFT);
    data[2U] = faultCode;

    (void)CanTransportSendExtFrame(CAN_PROTOCOL_ID_DC1_TXMSG2, data);
}

/**
 * @brief CAN 状态回传周期任务。
 * @param nowMs 当前毫秒 tick。
 * @return 无。
 * @note 统一发送 DBC 中底层输出帧，不读取 CAN 接收缓存，不执行控制命令。
 */
static void CanTransportTxStatusTask(uint32_t nowMs)
{
    if ((nowMs - gCanTransportLastStatusTxTickMs) < CAN_TRANSPORT_STATUS_TX_INTERVAL_MS)
    {
        return;
    }

    gCanTransportLastStatusTxTickMs = nowMs;
    CanTransportSendFcuSts1();
    CanTransportSendFcuSts2();
    CanTransportSendDc1TxMsg1();
    CanTransportSendDc1TxMsg2();
}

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
 * @note 只打印本项目接入统一命令的进氢、排气和风扇字段，避免旧 DCDC/PI 字段干扰现场判断。
 */
static void CanTransportLogFcuCtrl2(const CanProtocolFcuCtrl2 *ctrl,
                                    uint32_t sequence)
{
    if (ctrl == (const CanProtocolFcuCtrl2 *)0)
    {
        return;
    }

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN", "fcu_h2",
                 (uint32_t)ctrl->h2InEnable,
                 (uint32_t)ctrl->h2OutMode,
                 sequence);
    SWO_LogEvent("CAN", "fcu_fan",
                 (uint32_t)ctrl->fanPwmRequest,
                 0U,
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
 * @brief 提交 DC1_RxMsg1 的 SET_TARGET 参数命令。
 * @param dc1 输入参数，DC1_RxMsg1 解析字段。
 * @param sequence 输入参数，CAN 接收序号，用于 SWO 对齐提交结果。
 * @return 无。
 * @note 目标参数先进入统一命令缓存，后续由状态机统一执行层调用 DCDC_SetTargets。
 */
static void CanTransportSubmitDc1TargetCommand(const CanProtocolDc1RxMsg1 *dc1,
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
 * @brief 提交 DC1_RxMsg1 的开机/停机动作命令。
 * @param dc1 输入参数，DC1_RxMsg1 解析字段。
 * @param sequence 输入参数，CAN 接收序号，用于 SWO 对齐提交结果。
 * @return 无。
 * @note 动作命令提交后由状态机统一消费，CAN 协议层不直接改状态。
 */
static void CanTransportSubmitDc1RunStopCommand(const CanProtocolDc1RxMsg1 *dc1,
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
        /* 0 或未知模式只表示没有开停机动作，目标电压/电流仍由 SET_TARGET 参数链路验证。 */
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
 * @brief 提交 FCU_CTRL2 的风扇占空比参数命令。
 * @param ctrl 输入参数，FCU_CTRL2 解析字段。
 * @param sequence 输入参数，CAN 接收序号，用于 SWO 对齐提交结果。
 * @return 无。
 * @note FAN_PWM_REQ 按百分比处理，超过 100% 的值直接拒绝，不写入统一命令槽。
 */
static void CanTransportSubmitFcuFanCommand(const CanProtocolFcuCtrl2 *ctrl,
                                            uint32_t sequence)
{
#if (CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE != 0U)
    ControlCommand command = {
        CONTROL_COMMAND_TYPE_SET_FAN,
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

    if (ctrl == (const CanProtocolFcuCtrl2 *)0)
    {
        return;
    }

    if (ctrl->fanPwmRequest > CAN_TRANSPORT_FAN_DUTY_MAX_PCT)
    {
#if (SWO_LOG_CAN_ENABLE != 0U)
        /* 风扇请求超出百分比上限时只打印拒绝，不影响阀命令和其它 CAN 控制。 */
        SWO_LogEvent("CAN",
                     "fcu_fan_rej",
                     (uint32_t)ctrl->fanPwmRequest,
                     CAN_TRANSPORT_FAN_DUTY_MAX_PCT,
                     sequence);
#endif
        return;
    }

    command.timestampMs = HAL_GetTick();
    command.fanDutyPercent = (uint16_t)ctrl->fanPwmRequest;
    submitResult = ControlCommand_Submit(&command);

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN",
                 "fcu_fan_cmd",
                 (uint32_t)submitResult,
                 (uint32_t)ctrl->fanPwmRequest,
                 sequence);
#endif
#else
    (void)ctrl;
    (void)sequence;
#endif
}

/**
 * @brief 提交 FCU_CTRL2 的进氢阀和排气阀参数命令。
 * @param ctrl 输入参数，FCU_CTRL2 解析字段。
 * @param sequence 输入参数，CAN 接收序号，用于 SWO 对齐提交结果。
 * @return 无。
 * @note 阀没有反馈，本函数只把 DBC 命令意图写入统一命令槽，执行层再统一写 GPIO。
 */
static void CanTransportSubmitFcuValveCommand(const CanProtocolFcuCtrl2 *ctrl,
                                              uint32_t sequence)
{
#if (CAN_PROTOCOL_SUBMIT_COMMAND_ENABLE != 0U)
    ControlCommand command = {
        CONTROL_COMMAND_TYPE_SET_VALVE,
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

    if (ctrl == (const CanProtocolFcuCtrl2 *)0)
    {
        return;
    }

    command.timestampMs = HAL_GetTick();
    command.valveMask = (uint16_t)(CONTROL_COMMAND_VALVE_MASK_INLET |
                                   CONTROL_COMMAND_VALVE_MASK_PURGE);
    command.inletValveOn = (ctrl->h2InEnable != 0U) ? 1U : 0U;
    command.purgeValveOn = (ctrl->h2OutMode != 0U) ? 1U : 0U;
    submitResult = ControlCommand_Submit(&command);

#if (SWO_LOG_CAN_ENABLE != 0U)
    SWO_LogEvent("CAN",
                 "fcu_h2_cmd",
                 (uint32_t)submitResult,
                 (uint32_t)command.inletValveOn,
                 (uint32_t)command.purgeValveOn);
#endif
#else
    (void)ctrl;
    (void)sequence;
#endif
}

/**
 * @brief 处理主循环中的 CAN 协议解析。
 * @param nowMs 当前毫秒 tick。
 * @return 无。
 * @note 解析只在主循环执行；命令提交不能受 SWO 日志限频影响，避免 CAN 周期控制帧被漏处理。
 */
static void CanTransportProcessProtocol(uint32_t nowMs)
{
    CanProtocolFrame frame = {0U};
    CanProtocolDecodedMessage decoded; /* 解码结果结构含枚举字段，运行前用 memset 清零，避免编译器枚举初始化告警。 */
    uint32_t sequence = 0U;

    (void)memset(&decoded, 0, sizeof(decoded));

    if (CanTransportTakePendingFrame(&frame, &sequence) == 0U)
    {
        return;
    }

    if (CanProtocolDecodeFrame(&frame, &decoded) == 0U)
    {
        return;
    }

    if (decoded.messageType == CAN_PROTOCOL_MESSAGE_DC1_RXMSG1)
    {
        /* 控制命令必须每帧解析后立即提交，不能放在日志限频后面，否则 SWO 限频会顺带限制在线控制。 */
        CanTransportSubmitDc1TargetCommand(&decoded.dc1RxMsg1, sequence);
        CanTransportSubmitDc1RunStopCommand(&decoded.dc1RxMsg1, sequence);
    }
    else if (decoded.messageType == CAN_PROTOCOL_MESSAGE_FCU_CTRL2)
    {
        /* FCU_CTRL2 只接 DBC 中确认要用的风扇、进氢和排气字段，其它旧字段不进入控制链。 */
        CanTransportSubmitFcuFanCommand(&decoded.fcuCtrl2, sequence);
        CanTransportSubmitFcuValveCommand(&decoded.fcuCtrl2, sequence);
    }
    else
    {
        /* 其它状态/诊断帧当前只做解析日志，不产生业务副作用。 */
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
}

/**
 * @brief 初始化 CAN 传输自检。
 * @param 无。
 * @return 无。
 * @note 失败时直接返回，不阻塞主流程。
 */
void CanTransportInit(void)
{
    gCanTransportReady = 0U;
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
    gCanTransportReady = 1U;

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
    CanTransportTxStatusTask(nowMs);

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

    if (gCanTransportTxCount != gCanTransportLastLogTxCount)
    {
        /* 状态回传统一由 CanTransportTxStatusTask() 发送，TX 统计用于确认底层确实在周期输出。 */
        gCanTransportLastLogTxCount = gCanTransportTxCount;
        SWO_LogEvent("CAN", "tx_stat", gCanTransportTxCount, gCanTransportTxDropCount, (uint32_t)gCanTransportStatusLife);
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
