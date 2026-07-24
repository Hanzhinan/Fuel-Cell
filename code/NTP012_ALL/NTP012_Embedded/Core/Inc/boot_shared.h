/**
 * @file boot_shared.h
 * @brief 定义 NTP012 Bootloader 与 App 共用的 Flash 分区、升级标志和写入接口。
 *
 * 本文件只保存 Bootloader 与 App 必须共同理解的地址、状态和标志结构。
 * App 侧仅在收到“进入升级”命令时调用 BootFlagWriteForceUpgrade()；
 * Bootloader 侧在上电后读取标志区，决定等待升级、复制备份区或跳转 App。
 */
#ifndef BOOT_SHARED_H
#define BOOT_SHARED_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bootloader 固定起始地址：STM32 上电后从这里取向量表。 */
#define BOOT_FLASH_BASE_ADDR 0x08000000UL

/* Bootloader 区大小：占用 sector0 + sector1，共 32KB。 */
#define BOOT_FLASH_SIZE_BYTES 0x00008000UL

/* Boot 标志区地址：sector2，记录升级状态，不保存业务参数。 */
#define BOOT_FLAG_ADDR 0x08008000UL

/* Boot 标志区大小：sector2，共 16KB。 */
#define BOOT_FLAG_SIZE_BYTES 0x00004000UL

/* 参数区地址：sector3，后续在线标定参数专用，不与升级标志混放。 */
#define BOOT_PARAM_ADDR 0x0800C000UL

/* 参数区大小：sector3，共 16KB。 */
#define BOOT_PARAM_SIZE_BYTES 0x00004000UL

/* App 运行区地址：sector4 + sector5，App 工程必须链接到该地址。 */
#define BOOT_APP_ADDR 0x08010000UL

/* App 运行区大小：192KB，当前 App 约 55KB，后续策略代码仍有余量。 */
#define BOOT_APP_SIZE_BYTES 0x00030000UL

/* App 备份区地址：sector6 + sector7，升级时先写这里，避免破坏旧 App。 */
#define BOOT_BACKUP_ADDR 0x08040000UL

/* App 备份区大小：256KB，必须大于等于允许升级的最大 bin 大小。 */
#define BOOT_BACKUP_SIZE_BYTES 0x00040000UL

/* Boot 标志魔数：用于判断 sector2 中的数据是否属于当前 Bootloader。 */
#define BOOT_FLAG_MAGIC 0x4E545031UL

/* Boot 标志版本：标志结构变化时递增，避免旧结构被误解析。 */
#define BOOT_FLAG_VERSION 1UL

/* 485 自定义升级功能码：独立于普通 Modbus 寄存器读写。 */
#define BOOT_MODBUS_FUNC_UPGRADE 0x41U

/* 485 进入升级子命令：App 收到后写升级标志并复位。 */
#define BOOT_UPGRADE_SUBCMD_ENTER 0x00U

/**
 * @brief Bootloader 升级状态枚举。
 *
 * 状态只用于 Boot 标志区，不直接作为业务系统状态机状态。
 */
typedef enum
{
    kBootStateIdle = 0U,          /* 空闲：没有正在进行的升级。 */
    kBootStateForceUpgrade = 1U,  /* 强制进入 Bootloader：App 收到升级命令后写入。 */
    kBootStateDownloading = 2U,   /* 下载中：Bootloader 正在接收 bin 到备份区。 */
    kBootStateDownloadDone = 3U,  /* 下载完成：备份区 CRC32 已通过。 */
    kBootStateCopying = 4U,       /* 正在复制：Bootloader 正在把备份区复制到 App 区。 */
    kBootStateAppValid = 5U       /* App 有效：允许跳转运行区。 */
} BootState;

/**
 * @brief Bootloader 最近错误枚举。
 *
 * 错误码用于 485 查询升级状态，不影响旧 App 的普通 Modbus 故障码。
 */
typedef enum
{
    kBootErrorNone = 0U,          /* 无错误。 */
    kBootErrorInvalidSize = 1U,   /* 固件大小为 0 或超过备份区。 */
    kBootErrorInvalidOffset = 2U, /* 数据帧 offset 与当前写入位置不一致。 */
    kBootErrorFlash = 3U,         /* Flash 擦写失败。 */
    kBootErrorCrc = 4U,           /* 整包 CRC32 校验失败。 */
    kBootErrorInvalidApp = 5U     /* App 向量表非法，不能跳转。 */
} BootError;

/**
 * @brief Boot 标志区结构体。
 *
 * 结构体按 32 位对齐写入 Flash。字段固定为基础类型，避免编译器差异导致布局不可控。
 */
typedef struct
{
    uint32_t magic;       /* 魔数，必须等于 BOOT_FLAG_MAGIC。 */
    uint32_t version;     /* 标志结构版本，当前为 BOOT_FLAG_VERSION。 */
    uint32_t state;       /* 当前 BootState。 */
    uint32_t error;       /* 最近 BootError。 */
    uint32_t appSize;     /* 当前升级包大小，单位字节。 */
    uint32_t appCrc32;    /* 当前升级包 CRC32。 */
    uint32_t appVersion;  /* 上位机传入的软件版本号。 */
    uint32_t writeOffset; /* 备份区已写入字节数。 */
    uint32_t reserved[8]; /* 预留字段，后续扩展时保持结构大小和对齐。 */
} BootFlag;

/**
 * @brief 读取 Boot 标志区。
 * @param flag 输出标志结构体指针，不能为空。
 * @return true 表示读到有效标志，false 表示标志区为空或结构无效。
 * @note 本函数只读 Flash，不修改标志区。
 */
bool BootFlagRead(BootFlag *flag);

/**
 * @brief 写入完整 Boot 标志。
 * @param flag 待写入标志结构体指针，不能为空。
 * @return true 表示写入成功，false 表示 Flash 擦写失败。
 * @note 本函数会擦除整个 Boot 标志区，调用频率不能太高。
 */
bool BootFlagWrite(const BootFlag *flag);

/**
 * @brief 清空 Boot 标志区。
 * @param 无。
 * @return true 表示清空成功，false 表示擦除失败。
 * @note 升级取消或恢复空闲时调用，避免下次上电误进 Bootloader。
 */
bool BootFlagClear(void);

/**
 * @brief 写入“强制进入 Bootloader”标志。
 * @param 无。
 * @return true 表示写入成功，false 表示 Flash 写入失败。
 * @note App 收到 485 进入升级命令后调用，然后复位进入 Bootloader。
 */
bool BootFlagWriteForceUpgrade(void);

/**
 * @brief 判断 Boot 标志是否有效。
 * @param flag 待检查标志结构体指针，不能为空。
 * @return true 表示 magic/version 合法，false 表示无效。
 * @note 调用方仍需继续判断 state 是否符合当前流程。
 */
bool BootFlagIsValid(const BootFlag *flag);

/**
 * @brief 判断 App 运行区向量表是否看起来有效。
 * @param appAddr App 起始地址。
 * @return true 表示初始栈指针和复位向量在合理范围，false 表示不能跳转。
 * @note 只做最小安全检查，不能替代整包 CRC 校验。
 */
bool BootIsAppValid(uint32_t appAddr);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_SHARED_H */
