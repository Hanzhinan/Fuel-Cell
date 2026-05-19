#define FLASH_HELPER_C_

#include "flash_helper.h"

__ALIGNED(4)
flash_helper_typedef flash_helper_struct;

/**Flash操作函数,根据自己的函数修改函数体**/

// 指定地址读取一定个数的u32型数据
void FlashHelperReadDataEx(uint32_t addr, uint32_t *data, uint32_t datalen)
{
    STMFLASH_Read(addr, data, datalen);
}
// 指定地址写入一定个数的u32型数据
int FlashHelperWriteWordsEx(uint32_t addr, uint32_t *pBuffer, uint32_t NumToWrite)
{
    return FLASH_Write(addr, pBuffer, NumToWrite);
}
// 擦除某一个扇区
char FlashHelperEraseSectorEx(uint32_t sector_start_addr)
{
    return FLASH_Erase(sector_start_addr);
}

#define UserParaSize 71

void Para_Update(void)
{
    memset(flash_helper_struct.FlashHelperData, 0, UserSize);
    flash_helper_struct.FlashHelperData[0] = 0xEB908137;
    flash_helper_struct.FlashHelperData[1] = FanMinSpeed1;
    memcpy(&flash_helper_struct.FlashHelperData[2], &PileTargetTempterature, 2);
    memcpy(&flash_helper_struct.FlashHelperData[3], &DcDcStartVoltage, 4);
    memcpy(&flash_helper_struct.FlashHelperData[5], &TargetVoltage, 4);
    memcpy(&flash_helper_struct.FlashHelperData[6], &TargetCurrent, 4);
    flash_helper_struct.FlashHelperData[7] = Blow_ParaStructure[0].Current;
    flash_helper_struct.FlashHelperData[8] = Blow_ParaStructure[0].Interval;
    flash_helper_struct.FlashHelperData[9] = Blow_ParaStructure[0].Time;
    flash_helper_struct.FlashHelperData[10] = Blow_ParaStructure[1].Current;
    flash_helper_struct.FlashHelperData[11] = Blow_ParaStructure[1].Interval;
    flash_helper_struct.FlashHelperData[12] = Blow_ParaStructure[1].Time;
    flash_helper_struct.FlashHelperData[13] = Blow_ParaStructure[2].Current;
    flash_helper_struct.FlashHelperData[14] = Blow_ParaStructure[2].Interval;
    flash_helper_struct.FlashHelperData[15] = Blow_ParaStructure[2].Time;
    flash_helper_struct.FlashHelperData[16] = Blow_ParaStructure[3].Current;
    flash_helper_struct.FlashHelperData[17] = Blow_ParaStructure[3].Interval;
    flash_helper_struct.FlashHelperData[18] = Blow_ParaStructure[3].Time;
    flash_helper_struct.FlashHelperData[19] = Blow_ParaStructure[4].Current;
    flash_helper_struct.FlashHelperData[20] = Blow_ParaStructure[4].Interval;
    flash_helper_struct.FlashHelperData[21] = Blow_ParaStructure[4].Time;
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
    flash_helper_struct.FlashHelperData[81] = H2ConceProtSW;
    flash_helper_struct.FlashHelperData[82] = InH2PressProtSW;
    flash_helper_struct.FlashHelperData[83] = H2BotPrseeProtSW;
}
// value need up,for wins
void Para_Default(void)
{
    memset(flash_helper_struct.FlashHelperData, 0, flash_helper_struct.FlashHelperDataSize);
    float temp;
    flash_helper_struct.FlashHelperData[0] = 0xEB908137;
    flash_helper_struct.FlashHelperData[1] = 85;
    flash_helper_struct.FlashHelperData[2] = 20; // 温度
    temp = 30.0;
    memcpy(&flash_helper_struct.FlashHelperData[3], &temp, 4);
    temp = 3.0;
    memcpy(&flash_helper_struct.FlashHelperData[4], &temp, 4);
    temp = 54.0;
    memcpy(&flash_helper_struct.FlashHelperData[5], &temp, 4);
    temp = 14.0;
    memcpy(&flash_helper_struct.FlashHelperData[6], &temp, 4);
    flash_helper_struct.FlashHelperData[7] = 5;
    flash_helper_struct.FlashHelperData[8] = 30;
    flash_helper_struct.FlashHelperData[9] = 3;
    flash_helper_struct.FlashHelperData[10] = 8;
    flash_helper_struct.FlashHelperData[11] = 30;
    flash_helper_struct.FlashHelperData[12] = 3;
    flash_helper_struct.FlashHelperData[13] = 10;
    flash_helper_struct.FlashHelperData[14] = 30;
    flash_helper_struct.FlashHelperData[15] = 3;
    flash_helper_struct.FlashHelperData[16] = 12;
    flash_helper_struct.FlashHelperData[17] = 30;
    flash_helper_struct.FlashHelperData[18] = 3;
    flash_helper_struct.FlashHelperData[19] = 18;
    flash_helper_struct.FlashHelperData[20] = 30;
    flash_helper_struct.FlashHelperData[21] = 5;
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
    flash_helper_struct.FlashHelperData[81] = 1;
    flash_helper_struct.FlashHelperData[82] = 1;
    flash_helper_struct.FlashHelperData[83] = 1;
}

void Para_Read(void)
{
    FanMinSpeed1 = flash_helper_struct.FlashHelperData[1] & 0xFF;
    memcpy(&PileTargetTempterature, &flash_helper_struct.FlashHelperData[2], 2);
    memcpy(&DcDcStartVoltage, &flash_helper_struct.FlashHelperData[3], 4);
    memcpy(&TargetVoltage, &flash_helper_struct.FlashHelperData[5], 4);
    memcpy(&TargetCurrent, &flash_helper_struct.FlashHelperData[6], 4);
    Blow_ParaStructure[0].Current = flash_helper_struct.FlashHelperData[7] & 0xFF;
    Blow_ParaStructure[0].Interval = flash_helper_struct.FlashHelperData[8] & 0xFF;
    Blow_ParaStructure[0].Time = flash_helper_struct.FlashHelperData[9] & 0xFF;
    Blow_ParaStructure[1].Current = flash_helper_struct.FlashHelperData[10] & 0xFF;
    Blow_ParaStructure[1].Interval = flash_helper_struct.FlashHelperData[11] & 0xFF;
    Blow_ParaStructure[1].Time = flash_helper_struct.FlashHelperData[12] & 0xFF;
    Blow_ParaStructure[2].Current = flash_helper_struct.FlashHelperData[13] & 0xFF;
    Blow_ParaStructure[2].Interval = flash_helper_struct.FlashHelperData[14] & 0xFF;
    Blow_ParaStructure[2].Time = flash_helper_struct.FlashHelperData[15] & 0xFF;
    Blow_ParaStructure[3].Current = flash_helper_struct.FlashHelperData[16] & 0xFF;
    Blow_ParaStructure[3].Interval = flash_helper_struct.FlashHelperData[17] & 0xFF;
    Blow_ParaStructure[3].Time = flash_helper_struct.FlashHelperData[18] & 0xFF;
    Blow_ParaStructure[4].Current = flash_helper_struct.FlashHelperData[19] & 0xFF;
    Blow_ParaStructure[4].Interval = flash_helper_struct.FlashHelperData[20] & 0xFF;
    Blow_ParaStructure[4].Time = flash_helper_struct.FlashHelperData[21] & 0xFF;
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
    H2ConceProtSW = flash_helper_struct.FlashHelperData[81];
    InH2PressProtSW = flash_helper_struct.FlashHelperData[82];
    H2BotPrseeProtSW = flash_helper_struct.FlashHelperData[83];
}

/**
 * @brief  flash_helper_init
 * @param  sectors_addr  使用哪一个扇区保存数据(扇区开始地址)
 * @param  None
 * @param  None
 * @retval 0:成功
 * @example
 * @waing
 **/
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
 * @brief  更改完数组里面的值,调用此函数把数组数据写入flash
 * @param  None
 * @param  None
 * @param  None
 * @retval 0 sucess
 * @example
 * @waing
 **/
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
 * @brief   获取缓存的数据
 * @param   index 和数组的下标对应
 * @param   data  返回的数据
 * @param   datalen 获取的个数
 * @retval  0:成功
 * @warning
 * @example
 **/
int flash_helper_get(uint32_t index, uint32_t *data, uint32_t datalen)
{
    // 最大获取的个数不能超出实际最大能返回的个数
    if (datalen > FlashHelperDataLen - index)
        datalen = FlashHelperDataLen - index;
    FlashHelperReadDataEx(flash_helper_struct.FlashHelperSaveAddr + (index << 2), data, datalen);
    return 0;
}
