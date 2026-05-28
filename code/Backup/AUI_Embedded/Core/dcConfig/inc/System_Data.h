#ifndef __SYSTEM_DATA_H
#define __SYSTEM_DATA_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief DCDC 错误代码枚举
 * 使用位移或递增数字，方便状态机判断具体故障类型
 */
typedef enum
{
    DCDC_OK = 0,            // 正常运行
    DCDC_ERR_OVER_V,        // 输出过压
    DCDC_ERR_OVER_I,        // 输出过流
    DCDC_ERR_REVERSE_C,     // 反流保护（燃料电池倒灌）
    DCDC_ERR_OTP,           // 过温保护
    DCDC_ERR_INPUT_UNDER_V, // 堆栈电压过低（氢堆未准备好）
    DCDC_ERR_TIMEOUT        // 通讯或内部逻辑超时
} DCDC_Error_t;

/**
 * @brief 共享数据接口结构体
 * 放置在 Main 循环与 DCDC 中断之间交互的所有变量
 */
typedef struct
{
    /* --- 控制流：状态机(W) -> DCDC(R) --- */
    volatile bool enable_cmd;    // DCDC 开启使能
    volatile float target_v;     // 期望输出电压 (V)
    volatile float target_i_lim; // 期望电流限制 (A)

    /* --- 反馈流：DCDC(W) -> 状态机(R) --- */
    volatile bool is_running;         // DCDC 实际运行状态
    volatile float measure_v;         // 实测输出电压 (V)
    volatile float measure_i;         // 实测输出电流 (A)
    volatile bool is_dcm;             // 当前是否处于 DCM (断续模式)
    volatile float dcm_adj_gain;      // DCM 下的转换增益，建议初始设为 0.005
    volatile DCDC_Error_t error_code; // DCDC 错误码

} System_Interface_t;

// 在某个 .c 文件中定义实例，在其他地方引用
extern System_Interface_t g_sys_data;

#endif /* __SYSTEM_DATA_H */
