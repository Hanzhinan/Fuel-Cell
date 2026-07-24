/**
 * @file board_param.c
 * @brief 板级硬件装配配置。
 *
 * 本文件只保存当前样机实际安装的硬件开关，对外提供 BoardParamGet() 读取入口。
 * 典型调用关系：
 * 1. 系统上电后不需要初始化本文件，配置为只读静态常量。
 * 2. 自检、保护或 UI 诊断模块后续可调用 BoardParamGet() 判断某个传感器是否安装。
 * 3. 第一版只建立配置入口，不直接参与保护判断，避免改变当前可演示版本行为。
 */

#include "board_param.h"

/**
 * @brief 当前板级硬件装配默认配置。
 *
 * 新电堆暂未安装进氢压力传感器，因此 hasInH2PressureSensor 配置为 false。
 * 该配置只说明硬件装配事实，不代表传感器读数正常或异常。
 */
static const BoardParam kBoardParam =
{
    true,  /* 电堆温度传感器已安装。 */
    false, /* 新电堆进氢压力传感器暂未安装。 */
    true,  /* 进氢阀已安装。 */
    true,  /* 排气阀已安装。 */
    true,  /* 风扇 PWM 控制已安装。 */
    true   /* DCDC 升压模块已安装。 */
};

/**
 * @brief 获取当前板级硬件装配配置。
 * @param 无。
 * @return 当前板级硬件装配配置指针；返回值指向只读静态配置，不允许调用方修改。
 * @note 返回静态常量地址，不需要空指针保护；调用方只能读取，不能写入。
 */
const BoardParam *BoardParamGet(void)
{
    /* 板级配置目前不在线修改，直接返回只读静态配置。 */
    return &kBoardParam;
}
