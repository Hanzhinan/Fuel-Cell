/**
 * @file boot_upgrade.h
 * @brief 声明 Bootloader v1 的统一升级入口。
 *
 * 本文件定义 UpgradeBegin()、UpgradeWrite()、UpgradeEnd()、UpgradeAbort()
 * 和 UpgradeStatus()。485 协议层只调用这些入口；后续 CAN/4G 若接入升级，也只复用
 * 这些入口，不直接擦写 Flash。
 */
#ifndef BOOT_UPGRADE_H
#define BOOT_UPGRADE_H

#include <stdbool.h>
#include <stdint.h>

#include "boot_shared.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 升级开始子命令：payload 为固件大小、CRC32 和版本。 */
#define BOOT_UPGRADE_SUBCMD_BEGIN 0x01U

/* 升级数据子命令：payload 为 offset、长度和 bin 数据块。 */
#define BOOT_UPGRADE_SUBCMD_DATA 0x02U

/* 升级结束子命令：Bootloader 计算整包 CRC32，通过后复制到 App 区。 */
#define BOOT_UPGRADE_SUBCMD_END 0x03U

/* 升级查询子命令：返回状态、错误、写入进度和固件大小。 */
#define BOOT_UPGRADE_SUBCMD_QUERY 0x04U

/* 升级取消子命令：清空升级标志，继续保留旧 App。 */
#define BOOT_UPGRADE_SUBCMD_ABORT 0x05U

/* 单帧最大 bin 数据块：第一版取 128 字节，降低串口丢帧后重传成本。 */
#define BOOT_UPGRADE_MAX_DATA_BYTES 128U

/**
 * @brief 升级状态快照结构体。
 *
 * 该结构只用于 485 查询响应，不参与业务状态机。
 */
typedef struct
{
    uint32_t state;       /* 当前 BootState。 */
    uint32_t error;       /* 当前 BootError。 */
    uint32_t appSize;     /* 升级包总大小，单位字节。 */
    uint32_t writeOffset; /* 已写入备份区的字节数。 */
    uint32_t appVersion;  /* 上位机传入的软件版本号。 */
} BootUpgradeInfo;

/**
 * @brief 初始化升级上下文。
 * @param 无。
 * @return 无。
 * @note Bootloader 上电后先调用，用于读取 Boot 标志区并恢复 RAM 状态。
 */
void UpgradeInit(void);

/**
 * @brief 开始一次 bin 升级。
 * @param appSize 固件大小，单位字节。
 * @param appCrc32 固件整包 CRC32。
 * @param appVersion 上位机传入的软件版本号。
 * @return BootError，kBootErrorNone 表示开始成功。
 * @note 本函数会擦除备份区，不能在业务 App 运行过程中直接调用。
 */
BootError UpgradeBegin(uint32_t appSize, uint32_t appCrc32, uint32_t appVersion);

/**
 * @brief 写入一段 bin 数据到 App 备份区。
 * @param offset 本帧数据在固件中的偏移。
 * @param data 数据指针，不能为空。
 * @param length 数据长度，必须大于 0 且不超过 BOOT_UPGRADE_MAX_DATA_BYTES。
 * @return BootError，kBootErrorNone 表示写入成功。
 * @note offset 必须等于当前 writeOffset，避免乱序帧破坏镜像。
 */
BootError UpgradeWrite(uint32_t offset, const uint8_t *data, uint16_t length);

/**
 * @brief 结束升级并校验整包 CRC32。
 * @param 无。
 * @return BootError，kBootErrorNone 表示 CRC 通过并已置为下载完成。
 * @note CRC 失败不会擦除旧 App；复制动作由 Bootloader 主循环随后调用 UpgradeResumeIfNeeded() 完成。
 */
BootError UpgradeEnd(void);

/**
 * @brief 取消当前升级。
 * @param 无。
 * @return BootError，kBootErrorNone 表示取消成功。
 * @note 取消只清标志区，不擦旧 App；备份区残留数据下次 begin 会重新擦除。
 */
BootError UpgradeAbort(void);

/**
 * @brief 读取升级状态快照。
 * @param info 输出状态指针，不能为空。
 * @return 无。
 * @note 485 查询命令调用，用于返回当前 state/error/offset/size。
 */
void UpgradeStatus(BootUpgradeInfo *info);

/**
 * @brief 上电后恢复未完成的复制动作。
 * @param 无。
 * @return BootError，kBootErrorNone 表示无需处理或处理成功。
 * @note 下载中断电不破坏旧 App；复制中断电时 Bootloader 会尝试重新复制。
 */
BootError UpgradeResumeIfNeeded(void);

/**
 * @brief 判断当前是否可以跳转 App。
 * @param 无。
 * @return true 表示 App 向量表有效且没有必须停留的升级状态。
 * @note Bootloader 主循环用它决定是否离开升级等待窗口。
 */
bool UpgradeCanJumpApp(void);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_UPGRADE_H */
