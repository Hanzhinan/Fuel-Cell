/**
 * @file dcConfig.c
 * @brief 承接 CAN、定时器和旧配置同步入口。
 *
 * 本文件不再承接 UART/485 通信回调，UART 回调已经移动到 serial_uart_callbacks.c。
 * CAN FIFO1 接收回调当前受 NTP012_LEGACY_CAN_COMM_ENABLE 控制；默认只保留
 * TIM3/TIM5/TIM6 周期回调分发，以及
 * LIB_get_threshold() 旧阈值同步入口。这样串口通信入口集中在 Print/Transport
 * 分组内，dcConfig.c 后续只作为非串口的旧系统回调承接文件。
 */

#include "dcConfig.h"
#include "sys_ctrl.h"
#include "user.h"

#if (NTP012_LEGACY_CAN_COMM_ENABLE != 0U)
/* CAN 标准数据帧最大数据区长度：当前旧 CAN 回调按 8 字节缓存接收数据。 */
#define DC_CONFIG_CAN_RX_DATA_LEN 8U

/**
 * @brief CAN FIFO1 接收回调入口。
 * @param hcan HAL CAN 句柄。
 * @return 无。
 * @note 保持旧 CAN 分发路径，当前任务不调整 CAN 协议处理。
 */
void HAL_CAN_RxFifo1MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef RxMessage;
    uint8_t RxData[DC_CONFIG_CAN_RX_DATA_LEN];

    if (hcan == NULL)
    {
        return;
    }

    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO1, &RxMessage, RxData) == HAL_OK)
    {
        /* CAN 解析仍走旧回调，本次只保持 HAL 回调分发职责。 */
        HAL_CAN_RxFifo1Callback(RxMessage, RxData);
    }
}
#endif /* NTP012_LEGACY_CAN_COMM_ENABLE != 0U */

/* DCDC 高频控制中断入口：由 DCDC_TEST_Driver.c 提供实现。 */
extern void DCDC_Control_ISR(void);

/**
 * @brief TIM3 周期回调扩展入口。
 * @param htim HAL 定时器句柄。
 * @return 无。
 * @note 当前未使用 TIM3 业务逻辑，保留入口用于后续低频任务扩展。
 */
void USER_TIM3_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    (void)htim;
}

/**
 * @brief TIM5 周期回调扩展入口。
 * @param htim HAL 定时器句柄。
 * @return 无。
 * @note TIM5 当前用于触发 DCDC 控制 ISR，不在这里加入其他耗时逻辑。
 */
void USER_TIM5_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    (void)htim;
    DCDC_Control_ISR();
}


/**
 * @brief HAL 定时器周期回调统一入口。
 * @param htim HAL 定时器句柄。
 * @return 无。
 * @note 只做定时器实例分发，避免把具体任务逻辑混进 HAL 回调。
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == NULL)
    {
        return;
    }

    if (htim->Instance == TIM6)
    {
        /* TIM6 是旧系统节拍入口，继续转发给原有处理函数。 */
        USER_TIM_PeriodElapsedCallback(htim);
    }
    if (htim->Instance == TIM5)
    {
        /* TIM5 当前服务 DCDC 高频控制，不在这里插入其他任务。 */
        USER_TIM5_PeriodElapsedCallback(htim);
    }
    if (htim->Instance == TIM3)
    {
        /* TIM3 暂无业务，仍保留分发入口便于后续扩展。 */
        USER_TIM3_PeriodElapsedCallback(htim);
    }
}

/**
 * @brief TIM6 用户周期回调。
 * @param htim HAL 定时器句柄。
 * @return 无。
 * @note 继续调用旧 TIM6_PeriodElapsedCallback()，本次拆分不改变系统节拍逻辑。
 */
void USER_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    TIM6_PeriodElapsedCallback(htim);
}

/**
 * @brief 读取 DCDC 保护阈值配置到 SysDATE 缓存。
 * @param 无。
 * @return 无。
 * @note 该函数保留旧配置同步方式，不参与 Modbus/485 拆分。
 */
void LIB_get_threshold(void)
{
    /* 以下阈值来自配置宏，集中同步到 SysDATE 供旧 DCDC 保护代码读取。 */
    SysDATE.OV_OUT_val = OV_out_prot_val;
    SysDATE.UV_OUT_val = UV_out_prot_val;
    SysDATE.OC_OUT_I_val = OC_out_I_prot_val;

    SysDATE.UV_IN_val = UV_in_prot_val;
    SysDATE.OV_IN_val = OV_in_prot_val;
    SysDATE.OC_IN_I_val = OC_in_I_prot_val;

    SysDATE.IN_I_RATIO = DCDC_IN_I_RATIO;
    SysDATE.IN_V_RATIO = DCDC_IN_V_RATIO;
    SysDATE.OUT_I_RATIO = DCDC_OUT_I_RATIO;
    SysDATE.OUT_V_RATIO = DCDC_OUT_V_RATIO;
#if defined NT30AUDI_V1_0 || NT30AUDI_V2_0  || NT30AUDI_V2_1
    SysDATE.DC_V_D_RATIO = DCDC_OUT_V_D_RATIO;
    SysDATE.DC_L_I_RATIO = DCDC_L_I_RATIO;
#endif
}
