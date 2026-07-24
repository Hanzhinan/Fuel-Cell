#ifndef CAN_PROTOCOL_H
#define CAN_PROTOCOL_H

/**
 * @file can_protocol.h
 * @brief CAN 协议解析接口定义。
 *
 * 本文件只描述 CAN 帧到业务字段的解析结果，不直接控制状态机、DCDC、阀或风扇。
 * 当前解析 DBC 中的真实 8 字节扩展帧；控制执行由 can_transport.c 提交统一命令后再由状态机消费。
 * DBC 中的 VECTOR__INDEPENDENT_SIG_MSG 是 Vector 工具生成的 0 字节伪消息，不作为总线报文解析。
 *
 * 典型调用关系：
 * 1. `can_transport.c` 在 CAN 中断里缓存最新帧。
 * 2. `CanTransportTask()` 在主循环里调用 `CanProtocolDecodeFrame()`。
 * 3. 解码结果用于 SWO 诊断、统一命令提交和 CAN 状态回传打包对照。
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** CAN 经典帧最大数据长度，当前项目不使用 CAN FD。 */
#define CAN_PROTOCOL_DATA_LEN 8U

/** DBC 中 DC1_TxMsg2 的扩展帧 ID，用于 DCDC 故障状态回传和对端状态解析。 */
#define CAN_PROTOCOL_ID_DC1_TXMSG2 0x18FC2587UL

/** DBC 中 DC1_TxMsg1 的扩展帧 ID，用于 DCDC 输入输出电压电流回传和对端状态解析。 */
#define CAN_PROTOCOL_ID_DC1_TXMSG1 0x18FC1587UL

/** DBC 中 DC1_RxMsg1 的扩展帧 ID，当前用于 DCDC 目标命令解析验证。 */
#define CAN_PROTOCOL_ID_DC1_RXMSG1 0x18FC1A01UL

/** DBC 中 FCU_CTRL2 的扩展帧 ID，用于风扇、进氢阀和排气阀在线控制解析。 */
#define CAN_PROTOCOL_ID_FCU_CTRL2 0x18FF2C27UL

/** DBC 中 FCU_STS3 的扩展帧 ID，当前只做接收解析和 SWO 诊断。 */
#define CAN_PROTOCOL_ID_FCU_STS3 0x18FF9CA5UL

/** DBC 中 FCU_Sts2 的扩展帧 ID，当前只做接收解析和 SWO 诊断。 */
#define CAN_PROTOCOL_ID_FCU_STS2 0x18FF9BA5UL

/** DBC 中 FCU_Sts1 的扩展帧 ID，当前只做接收解析和 SWO 诊断。 */
#define CAN_PROTOCOL_ID_FCU_STS1 0x18FF9AA5UL

/** DBC 中 FCU_Ctrl 的扩展帧 ID，当前只做接收解析和 SWO 诊断。 */
#define CAN_PROTOCOL_ID_FCU_CTRL 0x18FF1C27UL

/**
 * @brief CAN 协议消息类型。
 *
 * 枚举顺序只用于软件内部判断，不代表故障优先级或控制优先级。
 */
typedef enum
{
    CAN_PROTOCOL_MESSAGE_UNKNOWN = 0,   /* 未识别或暂不解析的 CAN 帧。 */
    CAN_PROTOCOL_MESSAGE_DC1_TXMSG2 = 1, /* DBC 中的 DC1_TxMsg2 状态帧。 */
    CAN_PROTOCOL_MESSAGE_DC1_TXMSG1 = 2, /* DBC 中的 DC1_TxMsg1 状态帧。 */
    CAN_PROTOCOL_MESSAGE_DC1_RXMSG1 = 3, /* DBC 中的 DC1_RxMsg1 控制帧。 */
    CAN_PROTOCOL_MESSAGE_FCU_CTRL2 = 4,  /* DBC 中的 FCU_CTRL2 控制帧。 */
    CAN_PROTOCOL_MESSAGE_FCU_STS3 = 5,   /* DBC 中的 FCU_STS3 状态帧。 */
    CAN_PROTOCOL_MESSAGE_FCU_STS2 = 6,   /* DBC 中的 FCU_Sts2 状态帧。 */
    CAN_PROTOCOL_MESSAGE_FCU_STS1 = 7,   /* DBC 中的 FCU_Sts1 状态帧。 */
    CAN_PROTOCOL_MESSAGE_FCU_CTRL = 8    /* DBC 中的 FCU_Ctrl 控制帧。 */
} CanProtocolMessageType;

/**
 * @brief CAN 接收帧快照。
 *
 * 该结构由传输层从 HAL CAN 回调中复制出来，协议层只读本结构。
 */
typedef struct
{
    uint32_t id;                           /* CAN ID，扩展帧时为 29 位 ID。 */
    uint8_t dlc;                           /* 数据长度，范围 0~8。 */
    uint8_t isExtended;                    /* 1 表示扩展帧，0 表示标准帧。 */
    uint8_t data[CAN_PROTOCOL_DATA_LEN];   /* CAN 原始数据区，不足 8 字节时高位补 0。 */
} CanProtocolFrame;

/**
 * @brief DC1_TxMsg2 状态帧解析结果。
 *
 * 字段来自 `AS-0k2.dbc`，当前只保存原始值，不解释 DCDC 故障语义。
 */
typedef struct
{
    uint8_t faultLevel; /* DC_FAULTLVL，DCDC 故障等级原始值。 */
    uint8_t faultCode;  /* DC_FAULTCODE，DCDC 故障码原始值。 */
} CanProtocolDc1TxMsg2;

/**
 * @brief DC1_TxMsg1 状态帧解析结果。
 *
 * 电压、电流字段按 DBC 的 0.1 单位保存，便于直接和 CANoe 物理值对照。
 */
typedef struct
{
    uint16_t outputVoltage10x; /* DC_V_OUT，输出电压，单位 0.1V。 */
    uint16_t outputCurrent10x; /* DC_C_OUT，输出电流，单位 0.1A。 */
    uint16_t inputVoltage10x;  /* DC_V_IN，输入电压，单位 0.1V。 */
    uint16_t inputCurrent10x;  /* DC_C_IN，输入电流，单位 0.1A。 */
} CanProtocolDc1TxMsg1;

/**
 * @brief DC1_RxMsg1 控制帧解析结果。
 *
 * 字段定义来自 `E:\NTP012_mini\can\AS-0k2.dbc`，当前只做解析和打印，
 * 不直接写入 DCDC 目标值。
 */
typedef struct
{
    uint8_t runStopMode;     /* DCRunStopMode，运行/停止模式原始值。 */
    uint8_t controlMode;     /* DcCtrLMode，控制模式原始值。 */
    uint16_t voltageSet10x;  /* DC_V_SET，单位 0.1V。 */
    uint16_t currentSet10x;  /* DC_C_SET，单位 0.1A。 */
} CanProtocolDc1RxMsg1;

/**
 * @brief FCU_CTRL2 控制帧解析结果。
 *
 * 当前只保存 DBC 原始字节值，不执行进氢阀、排气阀、风扇或 DCDC 控制。
 */
typedef struct
{
    uint8_t dcCurrentRequest; /* DC_C_REQ，DCDC 电流请求原始值。 */
    uint8_t h2InEnable;       /* H2_inen，进氢使能原始值。 */
    uint8_t h2OutMode;        /* H2_out_mode，排气模式原始值。 */
    uint8_t dcEnable;         /* DC_EN，DCDC 使能原始值。 */
    uint8_t fanPwmRequest;    /* FAN_PWM_REQ，风扇 PWM 请求原始值。 */
    uint8_t ki;               /* ki，控制参数原始值。 */
    uint8_t kp;               /* kp，控制参数原始值。 */
} CanProtocolFcuCtrl2;

/**
 * @brief FCU_STS3 状态帧解析结果。
 *
 * 字段按 DBC 原始单位保存，用于 CANoe/SWO 联调观察。
 */
typedef struct
{
    uint8_t subState;       /* FCS_SUB_STATE，燃料电池子状态原始值。 */
    uint8_t ad1;            /* AD1，预留/模拟量原始值。 */
    uint8_t dcState;        /* DC_STATE，DCDC 状态原始值。 */
    uint8_t dcCurrentSet;   /* DC_C_SET，DCDC 电流设定原始值。 */
    uint16_t tr;            /* T_R，温度/预留 16 位原始值。 */
    uint16_t ad2;           /* AD2，预留/模拟量 16 位原始值。 */
} CanProtocolFcuSts3;

/**
 * @brief FCU_Sts2 状态帧解析结果。
 *
 * 电压、电流字段按 DBC 的 0.1 单位保存。
 */
typedef struct
{
    uint16_t fckVoltageOut10x; /* FCK_V_Out，电堆侧输出电压，单位 0.1V。 */
    uint16_t fckCurrentOut10x; /* FCK_I_Out，电堆侧输出电流，单位 0.1A。 */
    uint16_t fcsVoltageOut10x; /* FCS_V_Out，系统侧输出电压，单位 0.1V。 */
    uint16_t fcsCurrentOut10x; /* FCS_I_Out，系统侧输出电流，单位 0.1A。 */
} CanProtocolFcuSts2;

/**
 * @brief FCU_Sts1 状态帧解析结果。
 *
 * 温度字段已按 DBC 偏移量转换为摄氏度，其余字段保留 DBC 物理整数单位。
 */
typedef struct
{
    uint8_t status;          /* FCS_Sts，燃料电池系统状态。 */
    uint8_t faultList;       /* FCS_Flt_List，故障列表原始值。 */
    uint16_t powerOutW;      /* FCS_Pwr_Out，输出功率，单位 W。 */
    uint8_t fanPwmPct;       /* FCS_FAN_PWM，风扇 PWM，占空比百分比。 */
    int16_t fckTempC;        /* FCK_Temp，电堆温度，单位摄氏度。 */
    uint8_t h2PressureKpa;   /* FCS_H2pre，氢气压力，单位 kPa。 */
    uint8_t life;            /* FCS_Sts_Life，生命计数。 */
} CanProtocolFcuSts1;

/**
 * @brief FCU_Ctrl 控制帧解析结果。
 *
 * 当前只保存上位控制请求原始值，不直接执行系统开关机或功率控制。
 */
typedef struct
{
    uint8_t enable;          /* FCU_en，使能请求原始值。 */
    uint16_t powerRequestW;  /* FCU_PwrReq，功率请求，单位 W。 */
    uint8_t mode;            /* FCU_Mode，模式请求原始值。 */
    uint8_t voltageRequestV; /* FCU_UReq，电压请求，单位 V。 */
    uint8_t life;            /* FCU_Ctrl_life，生命计数。 */
} CanProtocolFcuCtrl;

/**
 * @brief CAN 协议解析后的统一结果。
 *
 * 为了保持解析结果直观可查，本结构保存所有 DBC 真实帧的解析字段。
 * 调用方根据 messageType 只读取对应成员。
 */
typedef struct
{
    CanProtocolMessageType messageType; /* 当前解析出的消息类型。 */
    CanProtocolDc1TxMsg2 dc1TxMsg2;     /* DC1_TxMsg2 的解析字段。 */
    CanProtocolDc1TxMsg1 dc1TxMsg1;     /* DC1_TxMsg1 的解析字段。 */
    CanProtocolDc1RxMsg1 dc1RxMsg1;     /* DC1_RxMsg1 的解析字段。 */
    CanProtocolFcuCtrl2 fcuCtrl2;       /* FCU_CTRL2 的解析字段。 */
    CanProtocolFcuSts3 fcuSts3;         /* FCU_STS3 的解析字段。 */
    CanProtocolFcuSts2 fcuSts2;         /* FCU_Sts2 的解析字段。 */
    CanProtocolFcuSts1 fcuSts1;         /* FCU_Sts1 的解析字段。 */
    CanProtocolFcuCtrl fcuCtrl;         /* FCU_Ctrl 的解析字段。 */
} CanProtocolDecodedMessage;

/**
 * @brief 解析一帧 CAN 数据。
 *
 * @param frame 输入参数，传输层缓存出的 CAN 帧快照。
 * @param decoded 输出参数，保存解析结果。
 * @return 1 表示识别并解析成功，0 表示参数无效、ID 不匹配或长度不足。
 * @note 本函数不产生任何控制动作，只做纯解析，方便 CANoe/SWO 联调验证。
 */
uint8_t CanProtocolDecodeFrame(const CanProtocolFrame *frame,
                               CanProtocolDecodedMessage *decoded);

#ifdef __cplusplus
}
#endif

#endif /* CAN_PROTOCOL_H */
