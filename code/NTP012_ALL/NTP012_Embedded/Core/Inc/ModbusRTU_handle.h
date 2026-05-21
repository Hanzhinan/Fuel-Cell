/**
 * @file ModbusRTU_handle.h
 * @brief 声明 Modbus RTU 通信寄存器、协议缓存结构和对外处理入口。
 *
 * 典型调用关系：ModbusRTU_Simple_Init() 在串口初始化后调用；串口接收中断或 DMA
 * 回调将字节交给 SerialProtocol_Simple_ProcessByte()；主循环周期调用
 * HyBMS_Simple_Callback() 解析完整帧并发送响应；update_system_data() 周期刷新 UI
 * 输入寄存器缓存。
 */
#ifndef __MODBUSRTU_HANDLE_H__
#define __MODBUSRTU_HANDLE_H__

#include <string.h>

#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_ctrl.h"
#include "tim.h"
#include "usart.h"
#include "flash_helper.h"
#include "modbus_registers.h"

/* Modbus 接收缓冲区长度：用于逐字节组装一帧 RTU 请求。 */
#define MODBUS_RX_BUFFER_SIZE 256U

/* Modbus 发送缓冲区长度：需要容纳最大输入寄存器响应帧。 */
#define MODBUS_TX_BUFFER_SIZE 256U

/* Modbus 最小帧长度：地址、功能码和 2 字节 CRC。 */
#define MODBUS_MIN_FRAME_LEN 4U

/* Modbus 最大帧长度：保留旧宏供边界判断和调试查看。 */
#define MODBUS_MAX_FRAME_LEN 256U

/* Modbus 临时帧容器：保存当前已组好的接收帧。 */
typedef struct
{
    uint8_t buffer[MODBUS_RX_BUFFER_SIZE]; /* 原始 RTU 请求帧缓存，包含地址和 CRC。 */
    uint16_t length;                       /* 当前完整请求帧长度。 */
    uint8_t slave_address;                 /* 请求帧中的从站地址。 */
    uint8_t function_code;                 /* 请求帧中的功能码。 */
} ModbusFrame;

/* 完整帧就绪标志：串口接收路径置 1，主循环处理完后清 0。 */
extern volatile uint8_t modbus_frame_ready;

/* 当前 Modbus 从站地址：初始化时设置，组帧和响应时共同使用。 */
extern uint8_t modbus_slave_address;

/* 初始化 Modbus 从站地址、接收缓存和 UI 注入缓存。 */
void ModbusRTU_Simple_Init(uint8_t slave_address);
/* 串口接收路径逐字节调用，用于组装完整 Modbus RTU 帧。 */
void SerialProtocol_Simple_ProcessByte(uint8_t byte);
/* 主循环周期调用，处理完整帧并发送响应。 */
void HyBMS_Simple_Callback(void);
/* 清空接收组帧缓存，通常在错误帧或缓冲区满时调用。 */
void Modbus_Reset_Rx_Buffer(void);
/* 兼容旧主循环调用名：当前只清空 Modbus RTU 接收缓存，不恢复旧 ECU 协议。 */
void SerialProtocol_Reset(void);
#endif
