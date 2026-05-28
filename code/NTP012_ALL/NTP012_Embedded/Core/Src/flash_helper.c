/**
 * @file flash_helper.c
 * @brief 维护运行参数的 Flash 保存、默认值恢复和读取接口。
 *
 * 典型调用关系：
 * 1. 系统上电初始化阶段调用 flash_helper_init()，从 Flash 读取参数；如果没有有效数据，则写入 Para_Default() 默认参数。
 * 2. 参数变化或关机保存时调用 flash_helper_update()，内部先执行 Para_Update() 打包当前参数，再写入 Flash。
 * 3. 调试或诊断需要读取原始参数时调用 flash_helper_get()。
 *
 * 当前文件仍保留旧参数表布局。对当前硬件不存在的保护开关，本文件在默认值、保存值和读取值三处直接写 0，
 * 避免 Flash 旧数据重新打开无效硬件保护。
 */
#define FLASH_HELPER_C_

#include "flash_helper.h"
#include "temperature_control.h"

__ALIGNED(4)
flash_helper_typedef flash_helper_struct; /* Flash 参数运行缓存，保存当前参数表、扇区地址和写入位置。 */

/* Flash 底层操作适配区：这里只封装 stmflash.c 的读、写、擦除接口，不直接决定业务参数语义。 */

/* Flash 参数表索引：氢浓度/泄漏保护开关，当前硬件未接入时必须固定为 0。 */
#define FLASH_HELPER_INDEX_H2_CONCE_PROT_SW 81U

/* Flash 参数表索引：氢瓶余量/瓶压保护开关，当前硬件未接入时必须固定为 0。 */
#define FLASH_HELPER_INDEX_H2_BOTTLE_PROT_SW 83U

/**
 * @brief 从指定 Flash 地址读取 32 位数据。
 * @param addr Flash 起始地址。
 * @param data 接收数据缓冲区，不能为 NULL。
 * @param datalen 读取的 32 位数据个数。
 * @return 无。
 * @note 本函数只做底层读取转发，调用者负责保证地址和长度落在合法 Flash 区域内。
 */
void FlashHelperReadDataEx(uint32_t addr, uint32_t *data, uint32_t datalen)
{
    STMFLASH_Read(addr, data, datalen);
}

/**
 * @brief 向指定 Flash 地址写入 32 位数据。
 * @param addr Flash 起始地址。
 * @param pBuffer 待写入数据缓冲区，不能为 NULL。
 * @param NumToWrite 写入的 32 位数据个数。
 * @return 底层 Flash 写入结果，0 表示成功，非 0 表示失败。
 * @note 本函数只做底层写入转发，写入前的擦除和边界检查由上层流程负责。
 */
int FlashHelperWriteWordsEx(uint32_t addr, uint32_t *pBuffer, uint32_t NumToWrite)
{
    return FLASH_Write(addr, pBuffer, NumToWrite);
}

/**
 * @brief 擦除指定 Flash 扇区。
 * @param sector_start_addr 扇区起始地址。
 * @return 底层擦除结果，0 表示成功，非 0 表示失败。
 * @note 当前参数保存使用固定用户扇区，调用者应避免传入程序代码所在扇区。
 */
char FlashHelperEraseSectorEx(uint32_t sector_start_addr)
{
    return FLASH_Erase(sector_start_addr);
}

/* 旧参数表有效用户参数数量，保留原值，当前写入仍使用 FlashHelperDataLen 整表布局。 */
#define UserParaSize 71

/**
 * @brief 将当前运行参数打包到 Flash 参数缓存。
 * @param 无。
 * @return 无。
 * @note 当前硬件不存在的保护开关在这里固定写 0，避免下次上电从 Flash 恢复出无效保护。
 */
void Para_Update(void)
{
    memset(flash_helper_struct.FlashHelperData, 0, UserSize);
    flash_helper_struct.FlashHelperData[0] = 0xEB908137;
    flash_helper_struct.FlashHelperData[1] = FanMinSpeed1;
    memcpy(&flash_helper_struct.FlashHelperData[2], &PileTargetTempterature, sizeof(PileTargetTempterature));
    memcpy(&flash_helper_struct.FlashHelperData[3], &DcDcStartVoltage, 4);
    memcpy(&flash_helper_struct.FlashHelperData[5], &TargetVoltage, 4);
    memcpy(&flash_helper_struct.FlashHelperData[6], &TargetCurrent, 4);
    /* 供氢运行吹扫参数已改由 hydrogen_control 模块接口设置，Flash [7]~[21] 保留不用。 */
    flash_helper_struct.FlashHelperData[65] = DC_Mode;
    //    flash_helper_struct.FlashHelperData[66] = BAT_realtimeInfo.Hy_TotalTimeH;
    //    flash_helper_struct.FlashHelperData[67] = BAT_realtimeInfo.Hy_TotalTimeM;
    //    flash_helper_struct.FlashHelperData[68] = BAT_realtimeInfo.Hy_TotalTimeS;
    flash_helper_struct.FlashHelperData[69] = BAT_realtimeInfo.Hy_TotalWh;
    flash_helper_struct.FlashHelperData[70] = HyCylinderCapacity;
    flash_helper_struct.FlashHelperData[71] = FanMinSpeed2;
    flash_helper_struct.FlashHelperData[72] = FanMinSpeed3;
    memcpy(&flash_helper_struct.FlashHelperData[73], &SpeedCurrent1, 4);
    memcpy(&flash_helper_struct.FlashHelperData[74], &SpeedCurrent2, 4);
    memcpy(&flash_helper_struct.FlashHelperData[75], &SpeedCurrent3, 4);
    flash_helper_struct.FlashHelperData[80] = EvnTempProtSW;
    flash_helper_struct.FlashHelperData[FLASH_HELPER_INDEX_H2_CONCE_PROT_SW] = 0U;
    flash_helper_struct.FlashHelperData[82] = InH2PressProtSW;
    flash_helper_struct.FlashHelperData[FLASH_HELPER_INDEX_H2_BOTTLE_PROT_SW] = 0U;
}
// value need up,for wins
/**
 * @brief 生成 Flash 参数默认值。
 * @param 无。
 * @return 无。
 * @note 默认值只打开真实硬件相关保护；氢浓度/泄漏、氢瓶余量/瓶压闭环在当前硬件上默认关闭。
 */
void Para_Default(void)
{
    float temp;

    memset(flash_helper_struct.FlashHelperData, 0, flash_helper_struct.FlashHelperDataSize);
    flash_helper_struct.FlashHelperData[0] = 0xEB908137;
    flash_helper_struct.FlashHelperData[1] = 85;
    /* 默认期望温度由温控模块定义和写入，Flash 这里只保存参数表镜像。 */
    TemperatureControlSetTargetTempC(TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C);
    memcpy(&flash_helper_struct.FlashHelperData[2], &PileTargetTempterature, sizeof(PileTargetTempterature));
    temp = 30.0;
    memcpy(&flash_helper_struct.FlashHelperData[3], &temp, 4);
    temp = 3.0;
    memcpy(&flash_helper_struct.FlashHelperData[4], &temp, 4);
    temp = 54.0;
    memcpy(&flash_helper_struct.FlashHelperData[5], &temp, 4);
    temp = 14.0;
    memcpy(&flash_helper_struct.FlashHelperData[6], &temp, 4);
    /* 供氢运行吹扫参数不再写入 Flash 默认表，避免历史参数影响当前电堆策略。 */
    flash_helper_struct.FlashHelperData[65] = 0;
    flash_helper_struct.FlashHelperData[66] = 0;
    flash_helper_struct.FlashHelperData[67] = 0;
    flash_helper_struct.FlashHelperData[68] = 0;
    flash_helper_struct.FlashHelperData[69] = 0;
    flash_helper_struct.FlashHelperData[70] = 1200;
    flash_helper_struct.FlashHelperData[71] = 15;
    flash_helper_struct.FlashHelperData[72] = 15;
    temp = 5.0f;
    memcpy(&flash_helper_struct.FlashHelperData[73], &temp, 4);
    temp = 11.0f;
    memcpy(&flash_helper_struct.FlashHelperData[74], &temp, 4);
    temp = 18.0f;
    memcpy(&flash_helper_struct.FlashHelperData[75], &temp, 4);
    flash_helper_struct.FlashHelperData[80] = 1;
    flash_helper_struct.FlashHelperData[FLASH_HELPER_INDEX_H2_CONCE_PROT_SW] = 0U;
    flash_helper_struct.FlashHelperData[82] = 1;
    flash_helper_struct.FlashHelperData[FLASH_HELPER_INDEX_H2_BOTTLE_PROT_SW] = 0U;
}

/**
 * @brief 从 Flash 参数缓存恢复运行参数。
 * @param 无。
 * @return 无。
 * @note 当前硬件不存在的保护开关在读取时固定为 0，防止历史 Flash 数据重新打开无效保护。
 */
void Para_Read(void)
{
    FanMinSpeed1 = flash_helper_struct.FlashHelperData[1] & 0xFF;
    /* 当前版本期望温度统一由温控模块默认值决定，避免历史 Flash 里的旧温度覆盖 28 degC。 */
    TemperatureControlSetTargetTempC(TEMPERATURE_CONTROL_DEFAULT_TARGET_TEMP_C);
    memcpy(&flash_helper_struct.FlashHelperData[2], &PileTargetTempterature, sizeof(PileTargetTempterature));
    memcpy(&DcDcStartVoltage, &flash_helper_struct.FlashHelperData[3], 4);
    memcpy(&TargetVoltage, &flash_helper_struct.FlashHelperData[5], 4);
    memcpy(&TargetCurrent, &flash_helper_struct.FlashHelperData[6], 4);
    /* 供氢运行吹扫参数不再从 Flash 读取，统一由 HydrogenControlSetPurgeParams() 设置。 */
    DC_Mode = (flash_helper_struct.FlashHelperData[65] & 0xFF);
    //    BAT_realtimeInfo.Hy_TotalTimeH = flash_helper_struct.FlashHelperData[66];
    //    BAT_realtimeInfo.Hy_TotalTimeM = flash_helper_struct.FlashHelperData[67];
    //    BAT_realtimeInfo.Hy_TotalTimeS = flash_helper_struct.FlashHelperData[68];
    BAT_realtimeInfo.Hy_TotalWh = flash_helper_struct.FlashHelperData[69];
    HyCylinderCapacity = flash_helper_struct.FlashHelperData[70];
    FanMinSpeed2 = flash_helper_struct.FlashHelperData[71];
    FanMinSpeed3 = flash_helper_struct.FlashHelperData[72];
    memcpy(&SpeedCurrent1, &flash_helper_struct.FlashHelperData[73], 4);
    memcpy(&SpeedCurrent2, &flash_helper_struct.FlashHelperData[74], 4);
    memcpy(&SpeedCurrent3, &flash_helper_struct.FlashHelperData[75], 4);
    EvnTempProtSW = flash_helper_struct.FlashHelperData[80];
    H2ConceProtSW = 0U;
    InH2PressProtSW = flash_helper_struct.FlashHelperData[82];
    H2BotPrseeProtSW = 0U;
}

/**
 * @brief 初始化 Flash 参数缓存并读取最近一次有效参数。
 * @param 无。
 * @return 0 表示初始化流程完成。
 * @note 如果扇区没有有效参数，本函数会写入 Para_Default() 默认参数；当前实现仍保留旧的整扇区扫描方式。
 */
int flash_helper_init(void)
{
    uint32_t i = 0;
    FlashHelperEraseSectorEx(ADDR_FLASH_SECTOR_7); // only for test
    flash_helper_struct.FlashHelperDataSize = FlashHelperDataLen * 4;
    /*扇区的开始地址*/
    flash_helper_struct.FlashHelperStartAddr = 0;
    /*扇区的结束地址*/
    flash_helper_struct.FlashHelperEndAddr = 0;
    /*记录当前操作的地址*/
    flash_helper_struct.FlashHelperSaveAddr = 0;

    flash_helper_struct.FlashHelperEndAddr = UserFlash + FLASH_SECTOR_SIZE - 1; // 扇区结束地址

    // 扇区开始地址
    flash_helper_struct.FlashHelperStartAddr = UserFlash;

    // 找到当前缓存到了哪个位置
    for (i = flash_helper_struct.FlashHelperStartAddr; i <= (flash_helper_struct.FlashHelperEndAddr - flash_helper_struct.FlashHelperDataSize + 1); i += flash_helper_struct.FlashHelperDataSize)
    {
        // 获取缓存的数据
        FlashHelperReadDataEx(i, flash_helper_struct.FlashHelperData, FlashHelperDataLen);

        // 有标识
        if (flash_helper_struct.FlashHelperData[FlashHelperDataLen - 1] == FlashHelperUUID)
        {
            // 当前数据保存的地址
            flash_helper_struct.FlashHelperSaveAddr = i;
        }
        else if (flash_helper_struct.FlashHelperData[FlashHelperDataLen - 1] == 0xffffffff)
        {
            // 没有缓存数据
            if (i == flash_helper_struct.FlashHelperStartAddr)
            {
                // 当前数据保存的地址
                flash_helper_struct.FlashHelperSaveAddr = flash_helper_struct.FlashHelperStartAddr;
                // 设置结尾标识符
                memset(flash_helper_struct.FlashHelperData, 0, sizeof(flash_helper_struct.FlashHelperData));
                Para_Default();
                flash_helper_struct.FlashHelperData[FlashHelperDataLen - 1] = FlashHelperUUID;
                FlashHelperWriteWordsEx(flash_helper_struct.FlashHelperSaveAddr, flash_helper_struct.FlashHelperData, FlashHelperDataLen);
            }
            else
            {
                // 获取缓存的数据
                FlashHelperReadDataEx(i - flash_helper_struct.FlashHelperDataSize, flash_helper_struct.FlashHelperData, FlashHelperDataLen);
            }
            break;
        }
        else
        {
            // 擦除这个扇区
            FlashHelperEraseSectorEx(UserFlash);
            // 当前数据保存的地址
            flash_helper_struct.FlashHelperSaveAddr = flash_helper_struct.FlashHelperStartAddr;

            break;
        }
    }
    Para_Read();
    return 0;
}

/**
 * @brief 将当前参数表追加写入 Flash。
 * @param 无。
 * @return 0 表示成功，1 表示擦除失败，2 表示写入失败。
 * @note 写入前会调用 Para_Update() 重新打包运行参数；写满用户扇区后会擦除并从扇区头重新写。
 */
int flash_helper_update(void)
{
    int state;
    // 先前保存数据的首地址 + 存数据的个数 = 这次保存数据的首地址
    flash_helper_struct.FlashHelperSaveAddr = flash_helper_struct.FlashHelperSaveAddr + flash_helper_struct.FlashHelperDataSize;

    // 这次保存数据的尾地址大于了该扇区尾地址
    // 超出范围,清除整个扇区,重新开始存储
    if ((flash_helper_struct.FlashHelperSaveAddr + flash_helper_struct.FlashHelperDataSize - 1) > flash_helper_struct.FlashHelperEndAddr)
    {
        // 擦除这个扇区
        state = FlashHelperEraseSectorEx(flash_helper_struct.FlashHelperStartAddr);
        if (state != 0)
        {
            return 1;
        }
        // 设置当前保存的地址为扇区首地址
        flash_helper_struct.FlashHelperSaveAddr = flash_helper_struct.FlashHelperStartAddr;
    }
    Para_Update();
    // 再次设置一下结尾标识符,防止用户操作不当戳改.
    flash_helper_struct.FlashHelperData[FlashHelperDataLen - 1] = FlashHelperUUID;
    // 更新flash数据
    state = FlashHelperWriteWordsEx(flash_helper_struct.FlashHelperSaveAddr, flash_helper_struct.FlashHelperData, FlashHelperDataLen);
    if (state != 0)
    {
        return 2;
    }
    return 0;
}

/**
 * @brief 从当前 Flash 参数记录中读取原始数据。
 * @param index 参数表起始下标。
 * @param data 接收数据缓冲区，不能为 NULL。
 * @param datalen 读取的 32 位数据个数，超过表尾时会自动截断。
 * @return 0 表示读取流程完成。
 * @note 本接口用于调试/诊断读取原始参数，不会做业务含义转换。
 */
int flash_helper_get(uint32_t index, uint32_t *data, uint32_t datalen)
{
    // 最大获取的个数不能超出实际最大能返回的个数
    if (datalen > FlashHelperDataLen - index)
        datalen = FlashHelperDataLen - index;
    FlashHelperReadDataEx(flash_helper_struct.FlashHelperSaveAddr + (index << 2), data, datalen);
    return 0;
}
