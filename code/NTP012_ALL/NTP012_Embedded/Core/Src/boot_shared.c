/**
 * @file boot_shared.c
 * @brief 实现 Bootloader 与 App 共用的 Boot 标志区读写和 App 合法性检查。
 *
 * 本文件对外提供 BootFlagRead()、BootFlagWrite()、BootFlagClear()、
 * BootFlagWriteForceUpgrade() 和 BootIsAppValid()。App 侧只在收到进入升级命令时
 * 写强制升级标志；Bootloader 上电后先读标志，再决定等待升级、复制备份区或跳转 App。
 */

#include "boot_shared.h"

#include <string.h>

/* STM32F407VE SRAM 起始地址：用于检查 App 向量表中的初始栈指针。 */
#define BOOT_SRAM_BASE_ADDR 0x20000000UL

/* STM32F407VE SRAM 大小：128KB，用于判断初始栈指针是否落在片内 SRAM。 */
#define BOOT_SRAM_SIZE_BYTES 0x00020000UL

/* STM32F407VE SRAM 结束地址：栈指针必须小于等于该地址。 */
#define BOOT_SRAM_END_ADDR (BOOT_SRAM_BASE_ADDR + BOOT_SRAM_SIZE_BYTES)

/* Boot 标志区所在 Flash sector：sector2 固定映射 0x08008000 ~ 0x0800BFFF。 */
#define BOOT_FLAG_FLASH_SECTOR FLASH_SECTOR_2

/* Flash 编程对齐字节数：BootFlag 结构按 32 位写入，避免半字写入顺序不清。 */
#define BOOT_FLASH_WORD_BYTES 4U

/**
 * @brief 进入 Flash 擦写临界区。
 * @param 无。
 * @return 进入前的 PRIMASK 状态，用于退出时恢复。
 * @note Flash 擦写期间关闭中断，避免中断取指或访问 Flash 造成写入流程异常。
 */
static uint32_t BootLockIrq(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    return primask;
}

/**
 * @brief 退出 Flash 擦写临界区。
 * @param primask 进入临界区前保存的 PRIMASK 状态。
 * @return 无。
 * @note 只在进入前中断为开启状态时重新开中断，避免破坏外层调用者的关中断语义。
 */
static void BootRestoreIrq(uint32_t primask)
{
    if (primask == 0U)
    {
        __enable_irq();
    }
}

/**
 * @brief 擦除 Boot 标志区所在 Flash sector。
 * @param 无。
 * @return true 表示擦除成功，false 表示 HAL 擦除失败。
 * @note sector2 只保存 Boot 标志，不放业务参数；擦除不会影响参数区和 App 区。
 */
static bool BootEraseFlagSector(void)
{
    FLASH_EraseInitTypeDef eraseInfo;
    uint32_t sectorError = 0U;
    HAL_StatusTypeDef status;

    (void)memset(&eraseInfo, 0, sizeof(eraseInfo));
    eraseInfo.TypeErase = FLASH_TYPEERASE_SECTORS;
    eraseInfo.Sector = BOOT_FLAG_FLASH_SECTOR;
    eraseInfo.NbSectors = 1U;
    eraseInfo.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    status = HAL_FLASHEx_Erase(&eraseInfo, &sectorError);
    if ((status != HAL_OK) || (sectorError != 0xFFFFFFFFUL))
    {
        /* 擦除失败时不能继续写标志，否则可能留下半有效升级状态。 */
        return false;
    }

    return true;
}

/**
 * @brief 判断 Boot 标志是否有效。
 * @param flag 待检查标志结构体指针，不能为空。
 * @return true 表示 magic/version/state 合法，false 表示无效。
 * @note state 也做边界检查，避免 Flash 空白区或损坏数据被误当成升级状态。
 */
bool BootFlagIsValid(const BootFlag *flag)
{
    if (flag == NULL)
    {
        return false;
    }

    if ((flag->magic != BOOT_FLAG_MAGIC) || (flag->version != BOOT_FLAG_VERSION))
    {
        return false;
    }

    if (flag->state > (uint32_t)kBootStateAppValid)
    {
        return false;
    }

    return true;
}

/**
 * @brief 读取 Boot 标志区。
 * @param flag 输出标志结构体指针，不能为空。
 * @return true 表示读到有效标志，false 表示标志区为空或结构无效。
 * @note 本函数不擦写 Flash，Bootloader 上电时可安全调用。
 */
bool BootFlagRead(BootFlag *flag)
{
    const BootFlag *flashFlag = (const BootFlag *)BOOT_FLAG_ADDR;

    if (flag == NULL)
    {
        return false;
    }

    /* 先整体复制到 RAM，避免调用方后续多次访问 Flash 结构体字段。 */
    (void)memcpy(flag, flashFlag, sizeof(BootFlag));

    return BootFlagIsValid(flag);
}

/**
 * @brief 写入完整 Boot 标志。
 * @param flag 待写入标志结构体指针，不能为空。
 * @return true 表示写入成功，false 表示 Flash 擦写失败。
 * @note 本函数每次会擦除 sector2；升级数据帧不应高频调用该函数。
 */
bool BootFlagWrite(const BootFlag *flag)
{
    BootFlag writeFlag;
    const uint32_t *wordData;
    uint32_t primask;
    uint32_t wordIndex;
    HAL_StatusTypeDef status;
    bool result = true;

    if (flag == NULL)
    {
        return false;
    }

    (void)memcpy(&writeFlag, flag, sizeof(writeFlag));
    writeFlag.magic = BOOT_FLAG_MAGIC;
    writeFlag.version = BOOT_FLAG_VERSION;

    primask = BootLockIrq();
    status = HAL_FLASH_Unlock();
    if (status != HAL_OK)
    {
        BootRestoreIrq(primask);
        return false;
    }

    if (BootEraseFlagSector() == false)
    {
        (void)HAL_FLASH_Lock();
        BootRestoreIrq(primask);
        return false;
    }

    wordData = (const uint32_t *)&writeFlag;
    for (wordIndex = 0U; wordIndex < (sizeof(BootFlag) / BOOT_FLASH_WORD_BYTES); wordIndex++)
    {
        uint32_t writeAddr = BOOT_FLAG_ADDR + (wordIndex * BOOT_FLASH_WORD_BYTES);
        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, writeAddr, (uint64_t)wordData[wordIndex]);
        if (status != HAL_OK)
        {
            /* 任一字写失败都认为标志无效，Bootloader 后续会继续跑旧 App。 */
            result = false;
            break;
        }
    }

    (void)HAL_FLASH_Lock();
    BootRestoreIrq(primask);
    return result;
}

/**
 * @brief 清空 Boot 标志区。
 * @param 无。
 * @return true 表示清空成功，false 表示擦除失败。
 * @note 升级取消或恢复空闲时调用，避免下次上电误进 Bootloader。
 */
bool BootFlagClear(void)
{
    uint32_t primask;
    HAL_StatusTypeDef status;
    bool result;

    primask = BootLockIrq();
    status = HAL_FLASH_Unlock();
    if (status != HAL_OK)
    {
        BootRestoreIrq(primask);
        return false;
    }

    result = BootEraseFlagSector();
    (void)HAL_FLASH_Lock();
    BootRestoreIrq(primask);

    return result;
}

/**
 * @brief 写入“强制进入 Bootloader”标志。
 * @param 无。
 * @return true 表示写入成功，false 表示 Flash 写入失败。
 * @note App 收到 485 进入升级命令后调用；复位后 Bootloader 将停留在升级等待状态。
 */
bool BootFlagWriteForceUpgrade(void)
{
    BootFlag flag;

    (void)memset(&flag, 0, sizeof(flag));
    flag.state = (uint32_t)kBootStateForceUpgrade;
    flag.error = (uint32_t)kBootErrorNone;

    return BootFlagWrite(&flag);
}

/**
 * @brief 判断 App 运行区向量表是否看起来有效。
 * @param appAddr App 起始地址。
 * @return true 表示初始栈指针和复位向量在合理范围，false 表示不能跳转。
 * @note 该检查只防止明显空白或越界 App；真正升级成功仍以整包 CRC32 为准。
 */
bool BootIsAppValid(uint32_t appAddr)
{
    uint32_t initialSp;
    uint32_t resetHandler;

    initialSp = *((const uint32_t *)appAddr);
    resetHandler = *((const uint32_t *)(appAddr + BOOT_FLASH_WORD_BYTES));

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
