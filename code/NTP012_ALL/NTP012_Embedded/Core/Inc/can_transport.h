#ifndef CAN_TRANSPORT_H
#define CAN_TRANSPORT_H

/**
 * @file can_transport.h
 * @brief CAN1 传输自检接口定义。
 *
 * 本模块用于底层 CAN 收发链路自检，不解析旧 host/ecu/bms 协议，
 * 不修改系统状态机、目标电压电流或保护参数。
 *
 * 典型调用：
 * 1. `CanTransportInit()` 在 `main.c` 初始化阶段调用一次。
 * 2. `CanTransportTask()` 在主循环低频调用，用于输出诊断日志。
 * 3. `CanTransportGetStats()` 在调试或 UI 映射时读取接收统计快照。
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** CAN 接收缓存长度：经典 CAN 单帧最多 8 字节。 */
#define CAN_TRANSPORT_RX_DATA_LEN 8U

/**
 * @brief CAN 自检统计结构体。
 *
 * 该结构只用于诊断显示，不参与控制决策。
 */
typedef struct
{
    uint32_t rxCount;      /* 已接收帧计数。 */
    uint32_t rxErrorCount; /* 接收读取失败计数。 */
    uint32_t lastRxId;     /* 最近一帧的 CAN ID。 */
    uint8_t lastRxDlc;     /* 最近一帧的 DLC。 */
    uint8_t lastRxIde;     /* 最近一帧的 IDE（标准帧/扩展帧）。 */
} CanTransportStats;

/**
 * @brief 初始化 CAN1 传输自检链路。
 * @param 无。
 * @return 无。
 * @note 仅配置接收链路，不主动发帧。
 */
void CanTransportInit(void);

/**
 * @brief CAN 传输层周期任务。
 * @param nowMs 当前毫秒 tick，由主循环传入。
 * @return 无。
 * @note 只做低频日志输出，不做业务命令解析。
 */
void CanTransportTask(uint32_t nowMs);

/**
 * @brief 获取 CAN 传输层统计快照。
 * @param stats 输出参数，保存当前统计；空指针时函数直接返回。
 * @return 无。
 */
void CanTransportGetStats(CanTransportStats *stats);

#ifdef __cplusplus
}
#endif

#endif /* CAN_TRANSPORT_H */
