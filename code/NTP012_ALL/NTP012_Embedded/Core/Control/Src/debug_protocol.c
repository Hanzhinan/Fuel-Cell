/**
 * @file debug_protocol.c
 * @brief 打包调试诊断载荷，供旧调试协议读取系统状态、故障现场和执行器命令状态。
 *
 * 典型调用关系：
 * 1. 上位机或旧调试入口请求诊断载荷时调用 DebugBuildDiagnosticPayload()。
 * 2. 本文件从 control_diagnostic 模块读取快照，再按固定字段顺序写入发送缓冲区。
 * 3. 本文件只打包数据，不触发状态切换、不控制阀、风扇或 DCDC。
 */
#include "debug_protocol.h"

#include <stddef.h>

#include "gpio.h"
#include "control_diagnostic.h"
#include "temperature_control.h"

/* 按高字节在前的顺序写入 16 位无符号数据。 */
static void DebugPutU16(uint8_t *buffer, uint8_t *index, uint16_t value)
{
    if ((buffer == NULL) || (index == NULL))
    {
        return;
    }

    /* 网页侧统一按大端顺序解析，这里保持协议顺序固定。 */
    buffer[*index] = (uint8_t)((value >> 8U) & 0xFFU);
    (*index)++;
    buffer[*index] = (uint8_t)(value & 0xFFU);
    (*index)++;
}

/* 按高字节在前的顺序写入 16 位有符号数据。 */
static void DebugPutI16(uint8_t *buffer, uint8_t *index, int16_t value)
{
    /* 有符号数直接按补码落在 16 位字段里，网页侧按 int16 还原即可。 */
    DebugPutU16(buffer, index, (uint16_t)value);
}

/* 按高字节在前的顺序写入 32 位无符号数据。 */
static void DebugPutU32(uint8_t *buffer, uint8_t *index, uint32_t value)
{
    if ((buffer == NULL) || (index == NULL))
    {
        return;
    }

    /* 事件时间戳需要完整保留 32 位毫秒计数，避免网页侧排序出错。 */
    buffer[*index] = (uint8_t)((value >> 24U) & 0xFFU);
    (*index)++;
    buffer[*index] = (uint8_t)((value >> 16U) & 0xFFU);
    (*index)++;
    buffer[*index] = (uint8_t)((value >> 8U) & 0xFFU);
    (*index)++;
    buffer[*index] = (uint8_t)(value & 0xFFU);
    (*index)++;
}

/* 打包网页上位机使用的诊断载荷；返回 0 表示缓冲区无效或长度不足。 */
uint8_t DebugBuildDiagnosticPayload(uint8_t *buffer, uint8_t bufferSize)
{
    uint8_t index = 0U;
    uint8_t valveStatus = 0U;
    DiagnosticInfo info = {0U};

    if ((buffer == NULL) || (bufferSize < DEBUG_PROTOCOL_DIAGNOSTIC_PAYLOAD_LEN))
    {
        /* 缓冲区不足时直接返回 0，调用方据此放弃发送。 */
        return 0U;
    }

    /* 先读取诊断快照，再采样当前执行器反馈，避免字段时序错位。 */
    DiagnosticGetInfo(&info);

    /* 阀门状态压成位标志，网页只需按位展开即可。 */
    if (HSD1_Status != 0U)
    {
        valveStatus |= 0x01U;
    }
    if (HSD2_Status != 0U)
    {
        valveStatus |= 0x02U;
    }

    /* 按协议固定顺序逐字段写入，保持网页解析表与固件一致。 */
    buffer[index] = DEBUG_PROTOCOL_PAYLOAD_VERSION;
    index++;
    buffer[index] = info.currentStatus;
    index++;
    buffer[index] = info.lastStatus;
    index++;
    buffer[index] = info.activeBugNumber;
    index++;
    buffer[index] = info.lastBugNumber;
    index++;
    buffer[index] = info.dcdcFaultCode;
    index++;
    buffer[index] = info.severity;
    index++;
    DebugPutU16(buffer, &index, info.protectId);
    DebugPutU16(buffer, &index, info.triggerCount);
    DebugPutU32(buffer, &index, info.tickMs);
    DebugPutU16(buffer, &index, info.pileVoltage10x);
    DebugPutU16(buffer, &index, info.pileCurrent10x);
    DebugPutU16(buffer, &index, info.dcVoltage10x);
    DebugPutU16(buffer, &index, info.dcCurrent10x);
    DebugPutI16(buffer, &index, info.pileTempC);
    DebugPutI16(buffer, &index, info.dcTempC);
    DebugPutI16(buffer, &index, info.envTempC);
    DebugPutU16(buffer, &index, info.inH2Pressure10x);

    /* 风扇占空比只允许 0..100，防止驱动层异常值污染网页显示。 */
    buffer[index] = (FAN_Duty_Data > 100U) ? 100U : (uint8_t)FAN_Duty_Data;
    index++;
    buffer[index] = valveStatus;
    index++;

    return index;
}
