/**
 * @file boot_modbus.h
 * @brief 声明 Bootloader 485 升级协议处理入口。
 *
 * Bootloader 主循环先调用 BootModbusInit() 绑定 USART1 句柄，再周期调用
 * BootModbusTask() 轮询接收升级帧。该模块只解析 0x41 自定义升级命令，
 * 不处理普通 0x03/0x04/0x10 业务寄存器。
 */
#ifndef BOOT_MODBUS_H
#define BOOT_MODBUS_H

#include <stdint.h>

#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 Bootloader 485 升级协议层。
 * @param huart USART1 句柄指针，不能为空。
 * @return 无。
 * @note 硬件 GPIO/USART 初始化由 boot_main.c 完成，本函数只保存句柄和清缓存。
 */
void BootModbusInit(UART_HandleTypeDef *huart);

/**
 * @brief Bootloader 主循环中的 485 升级协议任务。
 * @param 无。
 * @return 无。
 * @note 本函数使用非阻塞轮询收字节，收到完整帧后调用 Upgrade* 统一入口。
 */
void BootModbusTask(void);

/**
 * @brief 读取最近一次收到 485 字节的系统 tick。
 * @param 无。
 * @return HAL tick，单位 ms。
 * @note Bootloader 启动等待窗口使用该值判断是否有升级主机正在通信。
 */
uint32_t BootModbusLastTick(void);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_MODBUS_H */
