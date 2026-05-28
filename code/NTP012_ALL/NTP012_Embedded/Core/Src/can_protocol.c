/**
 * @file can_protocol.c
 * @brief CAN 协议解析实现。
 *
 * 本文件根据当前 DBC 对真实 8 字节扩展帧做字段拆解。
 * 当前只做纯解析，用于确认 CANoe 发送值和底层解析值一致；
 * 本文件不调用状态机、不写 DCDC 参数、不控制阀和风扇。
 *
 * 对外主要接口：
 * - `CanProtocolDecodeFrame()`：由 `can_transport.c` 的周期任务调用，
 *   输入一帧 CAN 快照，输出解析后的字段。
 *
 * 调用顺序：
 * 1. CAN 中断回调先把原始帧缓存到传输层。
 * 2. 主循环中的 `CanTransportTask()` 取出缓存帧。
 * 3. `CanTransportTask()` 调用本文件解析接口，并用 SWO 打印结果。
 */

#include "can_protocol.h"

/** 布尔真值，避免在本文件里引入额外布尔类型依赖。 */
#define CAN_PROTOCOL_TRUE 1U
/** 布尔假值，避免在本文件里引入额外布尔类型依赖。 */
#define CAN_PROTOCOL_FALSE 0U
/** DC1_TxMsg2 至少需要 3 字节：故障等级位于第 1 字节，故障码位于第 2 字节。 */
#define CAN_PROTOCOL_DC1_TXMSG2_MIN_DLC 3U
/** DC1_TxMsg1 使用完整 8 字节保存输入/输出电压电流。 */
#define CAN_PROTOCOL_DC1_TXMSG1_MIN_DLC 8U
/** DC1_RxMsg1 至少需要 5 字节：模式字节、目标电压 2 字节、目标电流 2 字节。 */
#define CAN_PROTOCOL_DC1_RXMSG1_MIN_DLC 5U
/** FCU_CTRL2 至少需要 7 字节：第 0~6 字节都有定义信号。 */
#define CAN_PROTOCOL_FCU_CTRL2_MIN_DLC 7U
/** FCU_STS3 使用完整 8 字节保存状态和预留量。 */
#define CAN_PROTOCOL_FCU_STS3_MIN_DLC 8U
/** FCU_Sts2 使用完整 8 字节保存 4 个 16 位物理量。 */
#define CAN_PROTOCOL_FCU_STS2_MIN_DLC 8U
/** FCU_Sts1 使用完整 8 字节保存状态、功率、温度、压力和生命计数。 */
#define CAN_PROTOCOL_FCU_STS1_MIN_DLC 8U
/** FCU_Ctrl 使用完整 8 字节保存使能、功率、电压和生命计数。 */
#define CAN_PROTOCOL_FCU_CTRL_MIN_DLC 8U
/** DBC 中 DCRunStopMode 位于第 0 字节高 4 位。 */
#define CAN_PROTOCOL_DC1_RUN_STOP_SHIFT 4U
/** DBC 中 DC_FAULTLVL 位于第 1 字节高 4 位。 */
#define CAN_PROTOCOL_DC1_FAULT_LEVEL_SHIFT 4U
/** 4 bit 信号掩码，用于拆出模式半字节。 */
#define CAN_PROTOCOL_NIBBLE_MASK 0x0FU
/** FCK_Temp 的 DBC 偏移量，原始字节减 40 后得到摄氏度。 */
#define CAN_PROTOCOL_FCK_TEMP_OFFSET_C (-40)

/**
 * @brief 清空解析结果结构体。
 *
 * @param decoded 输出参数，待清空的解析结果。
 * @return 无。
 * @note 解析失败或解析未知帧前先清空，避免上一次字段残留误导 SWO 观察。
 */
static void CanProtocolClearDecodedMessage(CanProtocolDecodedMessage *decoded)
{
    if (decoded == (CanProtocolDecodedMessage *)0)
    {
        return;
    }

    {
        const CanProtocolDecodedMessage emptyMessage = {
            CAN_PROTOCOL_MESSAGE_UNKNOWN,
            {0U, 0U},
            {0U, 0U, 0U, 0U},
            {0U, 0U, 0U, 0U},
            {0U, 0U, 0U, 0U, 0U, 0U, 0U},
            {0U, 0U, 0U, 0U, 0U, 0U},
            {0U, 0U, 0U, 0U},
            {0U, 0U, 0U, 0U, 0, 0U, 0U},
            {0U, 0U, 0U, 0U, 0U}
        };

        /* 统一清零所有帧字段，避免解析未知帧后保留上一次结果。 */
        *decoded = emptyMessage;
    }
}

/**
 * @brief 按大端顺序读取 16 位无符号值。
 *
 * @param highByte 高字节。
 * @param lowByte 低字节。
 * @return 合成后的 16 位值。
 * @note DBC 中 DC1_RxMsg1 的 16 位字段是 Motorola 大端布局，
 *       当前按字节边界读取，便于人工和 CANoe 数据区直接对照。
 */
static uint16_t CanProtocolReadU16Be(uint8_t highByte, uint8_t lowByte)
{
    uint16_t value = ((uint16_t)highByte) << 8U;

    value |= (uint16_t)lowByte;
    return value;
}

/**
 * @brief 按小端顺序读取 16 位无符号值。
 *
 * @param lowByte 低字节。
 * @param highByte 高字节。
 * @return 合成后的 16 位值。
 * @note DBC 中 @1+ 的 16 位字段在当前文件里都是字节对齐的小端布局。
 */
static uint16_t CanProtocolReadU16Le(uint8_t lowByte, uint8_t highByte)
{
    uint16_t value = ((uint16_t)highByte) << 8U;

    value |= (uint16_t)lowByte;
    return value;
}

/**
 * @brief 解析 DC1_TxMsg2 状态帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 DC1_TxMsg2 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note 当前只取故障等级和故障码原始值，不在协议层解释故障语义。
 */
static uint8_t CanProtocolDecodeDc1TxMsg2(const CanProtocolFrame *frame,
                                          CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_DC1_TXMSG2_MIN_DLC)
    {
        /* DLC 不足时不能读取故障码字节，直接拒绝解析，避免越界。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_DC1_TXMSG2;
    decoded->dc1TxMsg2.faultLevel =
        (uint8_t)((frame->data[1U] >> CAN_PROTOCOL_DC1_FAULT_LEVEL_SHIFT) &
                  CAN_PROTOCOL_NIBBLE_MASK);
    decoded->dc1TxMsg2.faultCode = frame->data[2U];

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 DC1_TxMsg1 状态帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 DC1_TxMsg1 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note DBC 中 4 个 16 位字段均为 Motorola 字节边界布局。
 */
static uint8_t CanProtocolDecodeDc1TxMsg1(const CanProtocolFrame *frame,
                                          CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_DC1_TXMSG1_MIN_DLC)
    {
        /* 状态帧 4 个 16 位字段占满 8 字节，长度不足时不做部分解析。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_DC1_TXMSG1;
    decoded->dc1TxMsg1.outputVoltage10x =
        CanProtocolReadU16Be(frame->data[0U], frame->data[1U]);
    decoded->dc1TxMsg1.outputCurrent10x =
        CanProtocolReadU16Be(frame->data[2U], frame->data[3U]);
    decoded->dc1TxMsg1.inputVoltage10x =
        CanProtocolReadU16Be(frame->data[4U], frame->data[5U]);
    decoded->dc1TxMsg1.inputCurrent10x =
        CanProtocolReadU16Be(frame->data[6U], frame->data[7U]);

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 DC1_RxMsg1 控制帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 DC1_RxMsg1 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note 本函数只解析字段，不判断目标电压/电流是否允许，也不写入 DCDC。
 */
static uint8_t CanProtocolDecodeDc1RxMsg1(const CanProtocolFrame *frame,
                                          CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_DC1_RXMSG1_MIN_DLC)
    {
        /* DLC 不足时不能读取目标电压/电流字段，直接拒绝解析，避免越界。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_DC1_RXMSG1;
    decoded->dc1RxMsg1.runStopMode =
        (uint8_t)((frame->data[0U] >> CAN_PROTOCOL_DC1_RUN_STOP_SHIFT) &
                  CAN_PROTOCOL_NIBBLE_MASK);
    decoded->dc1RxMsg1.controlMode =
        (uint8_t)(frame->data[0U] & CAN_PROTOCOL_NIBBLE_MASK);
    decoded->dc1RxMsg1.voltageSet10x =
        CanProtocolReadU16Be(frame->data[1U], frame->data[2U]);
    decoded->dc1RxMsg1.currentSet10x =
        CanProtocolReadU16Be(frame->data[3U], frame->data[4U]);

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 FCU_CTRL2 控制帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 FCU_CTRL2 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note 当前只解析请求字段，不执行进氢、排气、风扇或 DCDC 控制动作。
 */
static uint8_t CanProtocolDecodeFcuCtrl2(const CanProtocolFrame *frame,
                                         CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_FCU_CTRL2_MIN_DLC)
    {
        /* 第 6 字节保存 kp，长度不足时拒绝解析，避免日志显示半帧数据。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_FCU_CTRL2;
    decoded->fcuCtrl2.dcCurrentRequest = frame->data[0U];
    decoded->fcuCtrl2.h2InEnable = frame->data[1U];
    decoded->fcuCtrl2.h2OutMode = frame->data[2U];
    decoded->fcuCtrl2.dcEnable = frame->data[3U];
    decoded->fcuCtrl2.fanPwmRequest = frame->data[4U];
    decoded->fcuCtrl2.ki = frame->data[5U];
    decoded->fcuCtrl2.kp = frame->data[6U];

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 FCU_STS3 状态帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 FCU_STS3 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note DBC 中本帧使用 Intel 字节边界布局，16 位字段按小端读取。
 */
static uint8_t CanProtocolDecodeFcuSts3(const CanProtocolFrame *frame,
                                        CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_FCU_STS3_MIN_DLC)
    {
        /* 第 6~7 字节保存 AD2，长度不足时不做部分解析。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_FCU_STS3;
    decoded->fcuSts3.subState = frame->data[0U];
    decoded->fcuSts3.ad1 = frame->data[1U];
    decoded->fcuSts3.dcState = frame->data[2U];
    decoded->fcuSts3.dcCurrentSet = frame->data[3U];
    decoded->fcuSts3.tr = CanProtocolReadU16Le(frame->data[4U], frame->data[5U]);
    decoded->fcuSts3.ad2 = CanProtocolReadU16Le(frame->data[6U], frame->data[7U]);

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 FCU_Sts2 状态帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 FCU_Sts2 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note 4 个 16 位字段均为 Intel 字节边界布局，按 0.1 单位保存。
 */
static uint8_t CanProtocolDecodeFcuSts2(const CanProtocolFrame *frame,
                                        CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_FCU_STS2_MIN_DLC)
    {
        /* 状态帧占满 8 字节，长度不足时拒绝解析，避免物理量错位。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_FCU_STS2;
    decoded->fcuSts2.fckVoltageOut10x =
        CanProtocolReadU16Le(frame->data[0U], frame->data[1U]);
    decoded->fcuSts2.fckCurrentOut10x =
        CanProtocolReadU16Le(frame->data[2U], frame->data[3U]);
    decoded->fcuSts2.fcsVoltageOut10x =
        CanProtocolReadU16Le(frame->data[4U], frame->data[5U]);
    decoded->fcuSts2.fcsCurrentOut10x =
        CanProtocolReadU16Le(frame->data[6U], frame->data[7U]);

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 FCU_Sts1 状态帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 FCU_Sts1 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note 温度按 DBC 偏移量减 40，便于 SWO 直接看到摄氏度。
 */
static uint8_t CanProtocolDecodeFcuSts1(const CanProtocolFrame *frame,
                                        CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_FCU_STS1_MIN_DLC)
    {
        /* 本帧生命计数在第 7 字节，长度不足时不显示半帧状态。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_FCU_STS1;
    decoded->fcuSts1.status = frame->data[0U];
    decoded->fcuSts1.faultList = frame->data[1U];
    decoded->fcuSts1.powerOutW = CanProtocolReadU16Le(frame->data[2U], frame->data[3U]);
    decoded->fcuSts1.fanPwmPct = frame->data[4U];
    decoded->fcuSts1.fckTempC =
        (int16_t)((int16_t)frame->data[5U] + (int16_t)CAN_PROTOCOL_FCK_TEMP_OFFSET_C);
    decoded->fcuSts1.h2PressureKpa = frame->data[6U];
    decoded->fcuSts1.life = frame->data[7U];

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析 FCU_Ctrl 控制帧。
 *
 * @param frame 输入参数，CAN 原始帧快照。
 * @param decoded 输出参数，保存 FCU_Ctrl 解析字段。
 * @return 1 表示解析成功，0 表示 DLC 不足或参数无效。
 * @note 当前只解析上位请求，不执行系统开关机或功率控制。
 */
static uint8_t CanProtocolDecodeFcuCtrl(const CanProtocolFrame *frame,
                                        CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    if (frame->dlc < CAN_PROTOCOL_FCU_CTRL_MIN_DLC)
    {
        /* 本帧生命计数在第 7 字节，长度不足时不做控制请求解释。 */
        return CAN_PROTOCOL_FALSE;
    }

    decoded->messageType = CAN_PROTOCOL_MESSAGE_FCU_CTRL;
    decoded->fcuCtrl.enable = frame->data[0U];
    decoded->fcuCtrl.powerRequestW = CanProtocolReadU16Le(frame->data[1U], frame->data[2U]);
    decoded->fcuCtrl.mode = frame->data[3U];
    decoded->fcuCtrl.voltageRequestV = frame->data[4U];
    decoded->fcuCtrl.life = frame->data[7U];

    return CAN_PROTOCOL_TRUE;
}

/**
 * @brief 解析一帧 CAN 数据。
 *
 * @param frame 输入参数，传输层缓存出的 CAN 帧快照。
 * @param decoded 输出参数，保存解析结果。
 * @return 1 表示识别并解析成功，0 表示参数无效、ID 不匹配或长度不足。
 * @note 当前只解析 DBC 中真实 8 字节扩展帧；Vector 伪消息和未知帧保持 UNKNOWN。
 */
uint8_t CanProtocolDecodeFrame(const CanProtocolFrame *frame,
                               CanProtocolDecodedMessage *decoded)
{
    if ((frame == (const CanProtocolFrame *)0) ||
        (decoded == (CanProtocolDecodedMessage *)0))
    {
        return CAN_PROTOCOL_FALSE;
    }

    CanProtocolClearDecodedMessage(decoded);

    if (frame->isExtended == 0U)
    {
        /* DBC 里的真实报文都是扩展帧，标准帧不按本协议解释。 */
        return CAN_PROTOCOL_FALSE;
    }

    switch (frame->id)
    {
    case CAN_PROTOCOL_ID_DC1_TXMSG2:
        return CanProtocolDecodeDc1TxMsg2(frame, decoded);
    case CAN_PROTOCOL_ID_DC1_TXMSG1:
        return CanProtocolDecodeDc1TxMsg1(frame, decoded);
    case CAN_PROTOCOL_ID_DC1_RXMSG1:
        return CanProtocolDecodeDc1RxMsg1(frame, decoded);
    case CAN_PROTOCOL_ID_FCU_CTRL2:
        return CanProtocolDecodeFcuCtrl2(frame, decoded);
    case CAN_PROTOCOL_ID_FCU_STS3:
        return CanProtocolDecodeFcuSts3(frame, decoded);
    case CAN_PROTOCOL_ID_FCU_STS2:
        return CanProtocolDecodeFcuSts2(frame, decoded);
    case CAN_PROTOCOL_ID_FCU_STS1:
        return CanProtocolDecodeFcuSts1(frame, decoded);
    case CAN_PROTOCOL_ID_FCU_CTRL:
        return CanProtocolDecodeFcuCtrl(frame, decoded);
    default:
        /* 未在当前 DBC 真实报文列表里的 ID 只作为链路统计，不做字段解析。 */
        return CAN_PROTOCOL_FALSE;
    }
}
