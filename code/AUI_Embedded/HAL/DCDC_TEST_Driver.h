#ifndef __DCDC_TEST_DRIVER_H
#define __DCDC_TEST_DRIVER_H

#ifdef __cplusplus
extern "C"
{
#endif

/* ========== 包含头文件 ========== */
#include <stdint.h>
#include <stdbool.h>
#include "ADC_Driver.h"
#include "System_Data.h"

/* ========== 宏定义与系统参数 ========== */
#define PWM_FREQ 100000.0f // PWM频率 100kHz
#define ISR_FREQ 10000.0f  // 中断频率 10kHz
#define VOLT_LOOP_DIV 20   // 电压环分频 (500Hz)
#define CURRENT_LOOP_DIV 1 // 电流环分频 (10kHz)

    /* ========== 状态机枚举 ========== */
    typedef enum
    {
        SYS_IDLE,    // 待机状态 (PWM关闭) 0
        SYS_STARTUP, // 软启动过程 1
        SYS_RUN_CV,  // 恒压模式 (电压优先) 2
        SYS_RUN_CC,  // 恒流模式 (电流优先) 3
        SYS_STOPPING // 软停止模式 4
    } SystemState_t;

    /* ========== 物理参数限制 (外部可见部分) ========== */
    // extern float V_BUS_VOLTAGE;     // 目标输出电压值
    // extern float I_IN_ELECTRICITY;  // 目标输入电流值

    /* ========== 核心控制接口 ========== */

    /**
     * @brief DCDC控制系统初始化
     */
    void DCDC_System_Init(void);

    /**
     * @brief 启动DCDC转换器 (执行软启动)
     */
    void DCDC_Start(void);

    /**
     * @brief 软停止DCDC转换器 (按斜率降电流)
     */
    void DCDC_SoftStop(void);

    /**
     * @brief 紧急停止DCDC转换器 (立即关断)
     */
    void DCDC_Stop(void);

    /**
     * @brief DCDC控制中断服务程序
     * @note 应在定时器中断中调用，确保 10kHz 实时性
     */
    void DCDC_Control_ISR(void);

    /* ========== 辅助接口与参数整定 ========== */

    /**
     * @brief 设置运行状态为启动
     */
    void DCDC_Status_STARTUP_Set(void);

    /**
     * @brief 设置电压环PID参数
     */
    void DCDC_SetVoltageLoopParams(float Kp, float Ki);

    /**
     * @brief 设置电流环PID参数
     */
    void DCDC_SetCurrentLoopParams(float Kp, float Ki);

    /**
     * @brief 手动关闭PWM输出
     */
    void PWM_Disable(void);

    /* ========== 紧急关断内联函数声明 ========== */
    /* * 注意：由于 DCDC_ForceShutdown 在 .c 中定义为 static inline，
     * 正常情况下它只能在 .c 内部使用。
     * 如果需要在其他文件（如 main.c）中也能调用紧急关断逻辑，
     * 建议在 .c 中去掉 static，并在此处声明：
     */
    // void DCDC_ForceShutdown(DCDC_Error_t err);

#ifdef __cplusplus
}
#endif

#endif /* __DCDC_TEST_DRIVER_H */
