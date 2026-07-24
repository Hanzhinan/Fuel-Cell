/**
 * @file boot_upgrade.c
 * @brief 实现 Bootloader v1 的统一升级写 Flash、CRC32 校验和备份区复制流程。
 *
 * 典型调用顺序：Bootloader 上电后调用 UpgradeInit()，再调用
 * UpgradeResumeIfNeeded() 处理复制中断；485 协议层收到开始/数据/结束/取消/查询命令后，
 * 分别调用 UpgradeBegin()、UpgradeWrite()、UpgradeEnd()、UpgradeAbort() 和
 * UpgradeStatus()。本文件不解析 485 帧，也不控制业务状态机。
 */

#include "boot_upgrade.h"

#include <string.h>

/* App 运行区第一个 sector：sector4 固定映射 0x08010000。 */
#define BOOT_APP_FIRST_SECTOR FLASH_SECTOR_4

/* App 运行区 sector 数：sector4 64KB + sector5 128KB，共 192KB。 */
#define BOOT_APP_SECTOR_COUNT 2U

/* App 备份区第一个 sector：sector6 固定映射 0x08040000。 */
#define BOOT_BACKUP_FIRST_SECTOR FLASH_SECTOR_6

/* App 备份区 sector 数：sector6 + sector7，共 256KB。 */
#define BOOT_BACKUP_SECTOR_COUNT 2U

/* App 复位向量偏移：向量表第 2 个 32 位字为 Reset_Handler。 */
#define BOOT_APP_RESET_VECTOR_OFFSET 4U

/* STM32F407VE SRAM 起始地址：用于检查 bin 文件中的初始栈指针。 */
#define BOOT_SRAM_BASE_ADDR 0x20000000UL

/* STM32F407VE SRAM 大小：128KB，用于判断初始栈指针是否落在片内 SRAM。 */
#define BOOT_SRAM_SIZE_BYTES 0x00020000UL

/* STM32F407VE SRAM 结束地址：栈指针必须小于等于该地址。 */
#define BOOT_SRAM_END_ADDR (BOOT_SRAM_BASE_ADDR + BOOT_SRAM_SIZE_BYTES)

/* Flash 字节编程的最小长度：升级数据按字节写入，避免 bin 长度对齐限制。 */
#define BOOT_FLASH_BYTE_LEN 1U

/* CRC32 初始值：标准 CRC32 以全 1 开始。 */
#define BOOT_CRC32_INIT 0xFFFFFFFFUL

/* CRC32 多项式反射值：用于低位优先的软件 CRC32。 */
#define BOOT_CRC32_POLY 0xEDB88320UL

/* Boot 标志提交步进：下载中每 4KB 写一次标志，减少 sector2 擦写次数。 */
#define BOOT_FLAG_COMMIT_STEP_BYTES 0x00001000UL

/* 升级上下文：Bootloader 单线程运行，使用一个静态快照即可。 */
static BootFlag gBootFlag;

/* 最近一次写入 Boot 标志的 offset：用于控制下载中标志区擦写频率。 */
static uint32_t gLastCommitOffset = 0U;

/**
 * @brief 进入升级 Flash 擦写临界区。
 * @param 无。
 * @return 进入前的 PRIMASK 状态，用于退出时恢复。
 * @note 升级写备份区和复制 App 区时关闭中断，避免 Flash 正在编程时被中断打断。
 */
static uint32_t UpgradeLockIrq(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    return primask;
}

/**
 * @brief 退出升级 Flash 擦写临界区。
 * @param primask 进入临界区前保存的 PRIMASK 状态。
 * @return 无。
 * @note 只恢复进入前已经开启的中断，避免破坏外层关中断保护。
 */
static void UpgradeRestoreIrq(uint32_t primask)
{
    if (primask == 0U)
    {
        __enable_irq();
    }
}

/**
 * @brief 擦除连续 Flash sector。
 * @param firstSector 起始 sector 编号。
 * @param sectorCount sector 数量。
 * @return true 表示擦除成功，false 表示 HAL 擦除失败。
 * @note App 区和备份区擦除都走这里，避免两个流程维护两套擦除逻辑。
 */
static bool UpgradeEraseSectors(uint32_t firstSector, uint32_t sectorCount)
{
    FLASH_EraseInitTypeDef eraseInfo;
    uint32_t sectorError = 0U;
    HAL_StatusTypeDef status;

    if (sectorCount == 0U)
    {
        return false;
    }

    (void)memset(&eraseInfo, 0, sizeof(eraseInfo));
    eraseInfo.TypeErase = FLASH_TYPEERASE_SECTORS;
    eraseInfo.Sector = firstSector;
    eraseInfo.NbSectors = sectorCount;
    eraseInfo.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    status = HAL_FLASHEx_Erase(&eraseInfo, &sectorError);
    if ((status != HAL_OK) || (sectorError != 0xFFFFFFFFUL))
    {
        return false;
    }

    return true;
}

/**
 * @brief 按字节写入 Flash。
 * @param addr Flash 目标地址。
 * @param data 待写入数据指针，不能为空。
 * @param length 待写入长度，单位字节。
 * @return true 表示写入成功，false 表示 HAL 写入失败。
 * @note bin 文件按原始字节写入，避免文件长度不是 4 字节对齐时尾部处理复杂化。
 */
static bool UpgradeProgramBytes(uint32_t addr, const uint8_t *data, uint32_t length)
{
    uint32_t index;
    HAL_StatusTypeDef status;

    if ((data == NULL) || (length == 0U))
    {
        return false;
    }

    for (index = 0U; index < length; index++)
    {
        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE,
                                   addr + index,
                                   (uint64_t)data[index]);
        if (status != HAL_OK)
        {
            return false;
        }
    }

    return true;
}

/**
 * @brief 计算一段内存的 CRC32。
 * @param addr 待读取起始地址。
 * @param length 待读取长度，单位字节。
 * @return CRC32 结果。
 * @note Bootloader 使用软件 CRC32，避免第一版额外初始化 CRC 外设。
 */
static uint32_t UpgradeCalcCrc32(uint32_t addr, uint32_t length)
{
    uint32_t crc = BOOT_CRC32_INIT;
    uint32_t index;
    uint8_t bitIndex;

    for (index = 0U; index < length; index++)
    {
        crc ^= (uint32_t)(*((const uint8_t *)(addr + index)));
        for (bitIndex = 0U; bitIndex < 8U; bitIndex++)
        {
            if ((crc & 0x00000001UL) != 0UL)
            {
                crc = (crc >> 1U) ^ BOOT_CRC32_POLY;
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return crc ^ BOOT_CRC32_INIT;
}

/**
 * @brief 检查备份区 bin 是否像一个可运行 App。
 * @param 无。
 * @return true 表示向量表看起来属于 0x08010000 App，false 表示不能复制到运行区。
 * @note CRC 只能证明传输完整，不能证明用户选对了 bin；这里拦截无 Boot App 或 Bootloader bin。
 */
static bool UpgradeIsBackupAppValid(void)
{
    uint32_t initialSp = *((const uint32_t *)BOOT_BACKUP_ADDR);
    uint32_t resetHandler = *((const uint32_t *)(BOOT_BACKUP_ADDR + BOOT_APP_RESET_VECTOR_OFFSET));

    if ((initialSp < BOOT_SRAM_BASE_ADDR) || (initialSp > BOOT_SRAM_END_ADDR))
    {
        return false;
    }

    if ((resetHandler < BOOT_APP_ADDR) || (resetHandler >= (BOOT_APP_ADDR + BOOT_APP_SIZE_BYTES)))
    {
        return false;
    }

    return true;
}

/**
 * @brief 更新 RAM 中的 Boot 错误并写回标志区。
 * @param error 新错误码。
 * @return BootError，便于调用方直接返回。
 * @note 错误写回失败时仍返回原错误，避免把根因覆盖成 Flash 错误。
 */
static BootError UpgradeSetError(BootError error)
{
    gBootFlag.error = (uint32_t)error;
    (void)BootFlagWrite(&gBootFlag);
    return error;
}

/**
 * @brief 把备份区复制到 App 运行区。
 * @param 无。
 * @return BootError，kBootErrorNone 表示复制和向量表检查成功。
 * @note 复制前先写 kBootStateCopying，断电重启后 Bootloader 会重新复制，避免跳坏 App。
 */
static BootError UpgradeCopyToApp(void)
{
    uint32_t primask;
    uint32_t remainBytes;
    uint32_t copyOffset = 0U;
    HAL_StatusTypeDef status;

    if ((gBootFlag.appSize == 0U) || (gBootFlag.appSize > BOOT_APP_SIZE_BYTES))
    {
        return UpgradeSetError(kBootErrorInvalidSize);
    }

    gBootFlag.state = (uint32_t)kBootStateCopying;
    gBootFlag.error = (uint32_t)kBootErrorNone;
    if (BootFlagWrite(&gBootFlag) == false)
    {
        return kBootErrorFlash;
    }

    primask = UpgradeLockIrq();
    status = HAL_FLASH_Unlock();
    if (status != HAL_OK)
    {
        UpgradeRestoreIrq(primask);
        return UpgradeSetError(kBootErrorFlash);
    }

    if (UpgradeEraseSectors(BOOT_APP_FIRST_SECTOR, BOOT_APP_SECTOR_COUNT) == false)
    {
        (void)HAL_FLASH_Lock();
        UpgradeRestoreIrq(primask);
        return UpgradeSetError(kBootErrorFlash);
    }

    remainBytes = gBootFlag.appSize;
    while (remainBytes > 0U)
    {
        uint32_t chunkLen = remainBytes;

        if (chunkLen > BOOT_UPGRADE_MAX_DATA_BYTES)
        {
            chunkLen = BOOT_UPGRADE_MAX_DATA_BYTES;
        }

        if (UpgradeProgramBytes(BOOT_APP_ADDR + copyOffset,
                                (const uint8_t *)(BOOT_BACKUP_ADDR + copyOffset),
                                chunkLen) == false)
        {
            (void)HAL_FLASH_Lock();
            UpgradeRestoreIrq(primask);
            return UpgradeSetError(kBootErrorFlash);
        }

        copyOffset += chunkLen;
        remainBytes -= chunkLen;
    }

    (void)HAL_FLASH_Lock();
    UpgradeRestoreIrq(primask);

    if (BootIsAppValid(BOOT_APP_ADDR) == false)
    {
        return UpgradeSetError(kBootErrorInvalidApp);
    }

    gBootFlag.state = (uint32_t)kBootStateAppValid;
    gBootFlag.error = (uint32_t)kBootErrorNone;
    gBootFlag.writeOffset = gBootFlag.appSize;
    if (BootFlagWrite(&gBootFlag) == false)
    {
        return kBootErrorFlash;
    }

    return kBootErrorNone;
}

/**
 * @brief 初始化升级上下文。
 * @param 无。
 * @return 无。
 * @note 无有效标志时置为空闲，但不主动擦标志区，避免上电做无意义 Flash 操作。
 */
void UpgradeInit(void)
{
    if (BootFlagRead(&gBootFlag) == false)
    {
        (void)memset(&gBootFlag, 0, sizeof(gBootFlag));
        gBootFlag.state = (uint32_t)kBootStateIdle;
        gBootFlag.error = (uint32_t)kBootErrorNone;
    }

    gLastCommitOffset = gBootFlag.writeOffset;
}

/**
 * @brief 开始一次 bin 升级。
 * @param appSize 固件大小，单位字节。
 * @param appCrc32 固件整包 CRC32。
 * @param appVersion 上位机传入的软件版本号。
 * @return BootError，kBootErrorNone 表示开始成功。
 * @note 开始时擦除备份区，之前未完成下载会被放弃，旧 App 不受影响。
 */
BootError UpgradeBegin(uint32_t appSize, uint32_t appCrc32, uint32_t appVersion)
{
    uint32_t primask;
    HAL_StatusTypeDef status;

    if ((appSize == 0U) || (appSize > BOOT_BACKUP_SIZE_BYTES) || (appSize > BOOT_APP_SIZE_BYTES))
    {
        return UpgradeSetError(kBootErrorInvalidSize);
    }

    primask = UpgradeLockIrq();
    status = HAL_FLASH_Unlock();
    if (status != HAL_OK)
    {
        UpgradeRestoreIrq(primask);
        return UpgradeSetError(kBootErrorFlash);
    }

    if (UpgradeEraseSectors(BOOT_BACKUP_FIRST_SECTOR, BOOT_BACKUP_SECTOR_COUNT) == false)
    {
        (void)HAL_FLASH_Lock();
        UpgradeRestoreIrq(primask);
        return UpgradeSetError(kBootErrorFlash);
    }

    (void)HAL_FLASH_Lock();
    UpgradeRestoreIrq(primask);

    (void)memset(&gBootFlag, 0, sizeof(gBootFlag));
    gBootFlag.state = (uint32_t)kBootStateDownloading;
    gBootFlag.error = (uint32_t)kBootErrorNone;
    gBootFlag.appSize = appSize;
    gBootFlag.appCrc32 = appCrc32;
    gBootFlag.appVersion = appVersion;
    gBootFlag.writeOffset = 0U;
    gLastCommitOffset = 0U;

    if (BootFlagWrite(&gBootFlag) == false)
    {
        return kBootErrorFlash;
    }

    return kBootErrorNone;
}

/**
 * @brief 写入一段 bin 数据到 App 备份区。
 * @param offset 本帧数据在固件中的偏移。
 * @param data 数据指针，不能为空。
 * @param length 数据长度，必须大于 0 且不超过 BOOT_UPGRADE_MAX_DATA_BYTES。
 * @return BootError，kBootErrorNone 表示写入成功。
 * @note 第一版要求顺序传输，offset 不等于当前 writeOffset 会直接拒绝。
 */
BootError UpgradeWrite(uint32_t offset, const uint8_t *data, uint16_t length)
{
    uint32_t primask;
    HAL_StatusTypeDef status;

    if ((gBootFlag.state != (uint32_t)kBootStateDownloading) ||
        (data == NULL) ||
        (length == 0U) ||
        (length > BOOT_UPGRADE_MAX_DATA_BYTES))
    {
        return UpgradeSetError(kBootErrorInvalidOffset);
    }

    if ((offset != gBootFlag.writeOffset) ||
        (offset > gBootFlag.appSize) ||
        ((uint32_t)length > (gBootFlag.appSize - offset)))
    {
        return UpgradeSetError(kBootErrorInvalidOffset);
    }

    primask = UpgradeLockIrq();
    status = HAL_FLASH_Unlock();
    if (status != HAL_OK)
    {
        UpgradeRestoreIrq(primask);
        return UpgradeSetError(kBootErrorFlash);
    }

    if (UpgradeProgramBytes(BOOT_BACKUP_ADDR + offset, data, (uint32_t)length) == false)
    {
        (void)HAL_FLASH_Lock();
        UpgradeRestoreIrq(primask);
        return UpgradeSetError(kBootErrorFlash);
    }

    (void)HAL_FLASH_Lock();
    UpgradeRestoreIrq(primask);

    gBootFlag.writeOffset += (uint32_t)length;

    if (((gBootFlag.writeOffset - gLastCommitOffset) >= BOOT_FLAG_COMMIT_STEP_BYTES) ||
        (gBootFlag.writeOffset == gBootFlag.appSize))
    {
        /* 下载中低频提交进度，兼顾查询进度和 sector2 擦写寿命。 */
        if (BootFlagWrite(&gBootFlag) == false)
        {
            return kBootErrorFlash;
        }
        gLastCommitOffset = gBootFlag.writeOffset;
    }

    return kBootErrorNone;
}

/**
 * @brief 结束升级并校验整包 CRC32。
 * @param 无。
 * @return BootError，kBootErrorNone 表示 CRC 通过并已置为下载完成。
 * @note CRC 错误时只更新错误码，不擦旧 App；复制由 Bootloader 主循环随后执行。
 */
BootError UpgradeEnd(void)
{
    uint32_t crc32;

    if ((gBootFlag.state != (uint32_t)kBootStateDownloading) ||
        (gBootFlag.writeOffset != gBootFlag.appSize))
    {
        return UpgradeSetError(kBootErrorInvalidOffset);
    }

    crc32 = UpgradeCalcCrc32(BOOT_BACKUP_ADDR, gBootFlag.appSize);
    if (crc32 != gBootFlag.appCrc32)
    {
        return UpgradeSetError(kBootErrorCrc);
    }

    if (UpgradeIsBackupAppValid() == false)
    {
        /* CRC 正确但向量表不属于 App 区，说明很可能选错 bin，不能擦旧 App。 */
        return UpgradeSetError(kBootErrorInvalidApp);
    }

    gBootFlag.state = (uint32_t)kBootStateDownloadDone;
    gBootFlag.error = (uint32_t)kBootErrorNone;
    if (BootFlagWrite(&gBootFlag) == false)
    {
        return kBootErrorFlash;
    }

    return kBootErrorNone;
}

/**
 * @brief 取消当前升级。
 * @param 无。
 * @return BootError，kBootErrorNone 表示取消成功。
 * @note 取消不擦旧 App；下次升级 begin 会重新擦备份区。
 */
BootError UpgradeAbort(void)
{
    (void)memset(&gBootFlag, 0, sizeof(gBootFlag));
    gBootFlag.state = (uint32_t)kBootStateIdle;
    gBootFlag.error = (uint32_t)kBootErrorNone;
    gLastCommitOffset = 0U;

    if (BootFlagClear() == false)
    {
        return kBootErrorFlash;
    }

    return kBootErrorNone;
}

/**
 * @brief 读取升级状态快照。
 * @param info 输出状态指针，不能为空。
 * @return 无。
 * @note 指针为空时直接返回，避免查询响应路径访问非法地址。
 */
void UpgradeStatus(BootUpgradeInfo *info)
{
    if (info == NULL)
    {
        return;
    }

    info->state = gBootFlag.state;
    info->error = gBootFlag.error;
    info->appSize = gBootFlag.appSize;
    info->writeOffset = gBootFlag.writeOffset;
    info->appVersion = gBootFlag.appVersion;
}

/**
 * @brief 上电后恢复未完成的复制动作。
 * @param 无。
 * @return BootError，kBootErrorNone 表示无需处理或处理成功。
 * @note 下载中断电只停留 Bootloader 等待重新 begin；复制中断电则重新复制备份区。
 */
BootError UpgradeResumeIfNeeded(void)
{
    if (gBootFlag.error != (uint32_t)kBootErrorNone)
    {
        if (BootIsAppValid(BOOT_APP_ADDR) != false)
        {
            /* 已有旧 App 可运行时，升级错误只清升级标志，不继续停在 Bootloader。 */
            return UpgradeAbort();
        }

        /* 旧 App 也无效时不能强跳，保留错误状态等待重新烧录或重新升级。 */
        return (BootError)gBootFlag.error;
    }

    if ((gBootFlag.state == (uint32_t)kBootStateDownloadDone) ||
        (gBootFlag.state == (uint32_t)kBootStateCopying))
    {
        return UpgradeCopyToApp();
    }

    return kBootErrorNone;
}

/**
 * @brief 判断当前是否可以跳转 App。
 * @param 无。
 * @return true 表示 App 向量表有效且没有必须停留的升级状态。
 * @note force/download/download_done/copying 都必须停留 Bootloader，防止跳转时升级被打断。
 */
bool UpgradeCanJumpApp(void)
{
    if ((gBootFlag.state == (uint32_t)kBootStateForceUpgrade) ||
        (gBootFlag.state == (uint32_t)kBootStateDownloading) ||
        (gBootFlag.state == (uint32_t)kBootStateDownloadDone) ||
        (gBootFlag.state == (uint32_t)kBootStateCopying))
    {
        return false;
    }

    return BootIsAppValid(BOOT_APP_ADDR);
}
