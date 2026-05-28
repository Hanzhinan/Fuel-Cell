#ifndef SWO_LOG_H
#define SWO_LOG_H

/**
 * @file swo_log.h
 * @brief 提供基于 ITM/SWO 的轻量调试日志接口，用于 ST-LINK SWV 观察系统状态。
 *
 * 典型调用关系：main.c 在系统时钟和 HAL 初始化完成后调用 SWO_LogInit()；
 * 状态机、保护链、DCDC 等模块通过 SWO_LOG_xxx_EVENT() 宏按需输出关键事件。
 * 本文件只配置 SWO/PB3 和 ITM 端口 0，不占用 UART、DMA、RS485，也不依赖 printf 重定向。
 */

#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "swo_log_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 日志开关统一放在 swo_log_config.h，避免现场排查时误改 SWO/ITM 底层实现。 */

/* ITM 端口 0 使能掩码：本项目只使用端口 0 输出文本日志。 */
#define SWO_LOG_PORT_MASK 0x00000001UL

/**
 * @brief 配置 PB3 为 SWO 复用输出。
 *
 * @param 无。
 * @return 无。
 * @note 只在 SWO_LOG_CONFIGURE_PB3 使能时配置 GPIO；用于硬件 SWO 引脚已经引出的板子。
 */
static inline void SWO_LogConfigurePin(void)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U) && (SWO_LOG_CONFIGURE_PB3 != 0U)
    GPIO_InitTypeDef gpioInit = {0U};

    /* 打开 GPIOB 时钟并把 PB3 切到 TRACE 复用，供 ST-LINK 采集 SWO 数据。 */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpioInit.Pin = GPIO_PIN_3;
    gpioInit.Mode = GPIO_MODE_AF_PP;
    gpioInit.Pull = GPIO_NOPULL;
    gpioInit.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpioInit.Alternate = GPIO_AF0_TRACE;
    HAL_GPIO_Init(GPIOB, &gpioInit);
#endif
}

/**
 * @brief 初始化 TPI/ITM/SWO 输出通道。
 *
 * @param 无。
 * @return 无。
 * @note 在 HAL_Init() 和 SystemClock_Config() 之后调用，确保 SystemCoreClock 已更新。
 */
static inline void SWO_LogInit(void)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    uint32_t prescaler = 0U;
    uint32_t coreClock = SystemCoreClock;

    SWO_LogConfigurePin();

    /* 根据当前内核时钟计算 SWO 分频；配置错误会导致上位机 SWV 解码乱码。 */
    if ((SWO_LOG_BAUD_HZ > 0U) && (coreClock > SWO_LOG_BAUD_HZ))
    {
        prescaler = (coreClock / SWO_LOG_BAUD_HZ) - 1U;
    }

    /* 使能 CoreSight trace，并选择异步 Manchester/UART 风格 SWO 输出协议。 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DBGMCU->CR &= ~(DBGMCU_CR_TRACE_MODE);
    DBGMCU->CR |= DBGMCU_CR_TRACE_IOEN;

    TPI->ACPR = (prescaler & TPI_ACPR_PRESCALER_Msk);
    TPI->SPPR = 2U;
    TPI->FFCR = 0U;

    /* 解锁并启动 ITM 端口 0，后续字符写入 ITM->PORT[0]。 */
    ITM->LAR = 0xC5ACCE55UL;
    ITM->TCR = 0U;
    ITM->TPR = 0U;
    ITM->TER = SWO_LOG_PORT_MASK;
    /* CubeProgrammer 的 SWV printf 窗口只需要 ITM stimulus 文本。
     * 关闭 TSENA/SYNCENA，避免时间戳/同步二进制包混进文本流，现场表现就是方块、缺字或行内容被插断。 */
    ITM->TCR = ITM_TCR_ITMENA_Msk |
               ITM_TCR_SWOENA_Msk |
               (1UL << ITM_TCR_TraceBusID_Pos);
#endif
}

/**
 * @brief 判断 ITM/SWO 当前是否可写。
 *
 * @param 无。
 * @return 1 表示可写，0 表示未使能或 SWV 未就绪。
 * @note 用于发送前保护，避免调试器未连接时无意义地写 ITM 端口。
 */
static inline uint8_t SWO_LogIsReady(void)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    return (((ITM->TCR & ITM_TCR_ITMENA_Msk) != 0UL) &&
            ((ITM->TER & SWO_LOG_PORT_MASK) != 0UL) &&
            (ITM->PORT[0U].u32 != 0UL)) ? 1U : 0U;
#else
    return 0U;
#endif
}

/**
 * @brief 输出一个字符到 ITM 端口 0。
 *
 * @param ch 待输出字符。
 * @return 无。
 * @note 带有限重试，SWV 未打开时会放弃本字符，避免阻塞控制周期。
 */
static inline void SWO_LogPutChar(char ch)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    uint32_t retry = SWO_LOG_CHAR_RETRY_COUNT;

    /* 等待 ITM 端口短暂就绪；重试次数固定，防止现场未连 SWO 时卡住。 */
    while ((SWO_LogIsReady() == 0U) && (retry > 0U))
    {
        retry--;
    }

    /* 只有确认端口可写才访问 ITM，避免无调试器时产生无效等待。 */
    if (SWO_LogIsReady() != 0U)
    {
        ITM->PORT[0U].u8 = (uint8_t)ch;
    }
#else
    (void)ch;
#endif
}

/**
 * @brief 输出以 '\0' 结尾的字符串。
 *
 * @param text 待输出字符串指针，可为空。
 * @return 无。
 * @note 空指针直接返回，防止日志调用点传入异常指针导致 HardFault。
 */
static inline void SWO_LogWrite(const char *text)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    if (text == (const char *)0)
    {
        return;
    }

    /* 逐字符输出，保持实现轻量，不引入 printf 和格式化库。 */
    while (*text != '\0')
    {
        SWO_LogPutChar(*text);
        text++;
    }
#else
    (void)text;
#endif
}

/**
 * @brief 以十进制输出 uint32_t 数值。
 *
 * @param value 待输出无符号数值。
 * @return 无。
 * @note 使用固定栈缓冲区反向转换，避免动态内存和 sprintf。
 */
static inline void SWO_LogWriteU32(uint32_t value)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    char buffer[10];
    uint8_t index = 0U;

    if (value == 0U)
    {
        SWO_LogPutChar('0');
        return;
    }

    /* uint32_t 最大 10 位十进制数字，缓冲区边界用 sizeof 保护。 */
    while ((value > 0U) && (index < (uint8_t)sizeof(buffer)))
    {
        buffer[index] = (char)('0' + (value % 10U));
        value /= 10U;
        index++;
    }

    /* 反向写出，得到正常十进制顺序。 */
    while (index > 0U)
    {
        index--;
        SWO_LogPutChar(buffer[index]);
    }
#else
    (void)value;
#endif
}

/**
 * @brief 以十进制输出 int32_t 数值。
 *
 * @param value 待输出有符号数值。
 * @return 无。
 * @note 对 INT32_MIN 做无符号转换处理，避免直接取负造成有符号溢出。
 */
static inline void SWO_LogWriteI32(int32_t value)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    if (value < 0)
    {
        SWO_LogPutChar('-');
        /* 先转无符号再做补码取反，避免 -INT32_MIN 的未定义行为。 */
        SWO_LogWriteU32(((uint32_t)(~((uint32_t)value))) + 1U);
    }
    else
    {
        SWO_LogWriteU32((uint32_t)value);
    }
#else
    (void)value;
#endif
}

/**
 * @brief 以 0x0000 格式输出 16 位十六进制数。
 *
 * @param value 待输出数值。
 * @return 无。
 * @note 用于故障码、寄存器值等字段，固定输出 4 个十六进制字符。
 */
static inline void SWO_LogWriteHex16(uint16_t value)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    static const char hex[] = "0123456789ABCDEF";
    int8_t shift;

    SWO_LogWrite("0x");
    /* 固定从高半字节到低半字节输出，便于 SWV 日志人工比对。 */
    for (shift = 12; shift >= 0; shift -= 4)
    {
        SWO_LogPutChar(hex[(value >> (uint8_t)shift) & 0x0FU]);
    }
#else
    (void)value;
#endif
}

/**
 * @brief 输出一条带 3 个无符号参数的事件日志。
 *
 * @param module 模块名字符串。
 * @param event 事件名字符串。
 * @param value0 参数 a。
 * @param value1 参数 b。
 * @param value2 参数 c。
 * @return 无。
 * @note 日志格式固定，避免不同模块自行拼接导致上位机难以过滤。
 */
static inline void SWO_LogEvent(const char *module,
                                const char *event,
                                uint32_t value0,
                                uint32_t value1,
                                uint32_t value2)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    /* 统一带 HAL tick，方便和 UI/Modbus 轮询时间线对齐。 */
    SWO_LogPutChar('[');
    SWO_LogWriteU32(HAL_GetTick());
    SWO_LogWrite("] ");
    SWO_LogWrite(module);
    SWO_LogPutChar(' ');
    SWO_LogWrite(event);
    SWO_LogWrite(" a=");
    SWO_LogWriteU32(value0);
    SWO_LogWrite(" b=");
    SWO_LogWriteU32(value1);
    SWO_LogWrite(" c=");
    SWO_LogWriteU32(value2);
    SWO_LogWrite("\r\n");
#else
    (void)module;
    (void)event;
    (void)value0;
    (void)value1;
    (void)value2;
#endif
}

/**
 * @brief 输出一条带 3 个有符号参数的事件日志。
 *
 * @param module 模块名字符串。
 * @param event 事件名字符串。
 * @param value0 参数 a。
 * @param value1 参数 b。
 * @param value2 参数 c。
 * @return 无。
 * @note 主要用于温度、压力等可能带符号或需要负值标记的采样字段。
 */
static inline void SWO_LogEventI32(const char *module,
                                   const char *event,
                                   int32_t value0,
                                   int32_t value1,
                                   int32_t value2)
{
#if (SWO_LOG_GLOBAL_ENABLE != 0U)
    /* 与无符号事件保持同一输出格式，便于同一解析规则查看。 */
    SWO_LogPutChar('[');
    SWO_LogWriteU32(HAL_GetTick());
    SWO_LogWrite("] ");
    SWO_LogWrite(module);
    SWO_LogPutChar(' ');
    SWO_LogWrite(event);
    SWO_LogWrite(" a=");
    SWO_LogWriteI32(value0);
    SWO_LogWrite(" b=");
    SWO_LogWriteI32(value1);
    SWO_LogWrite(" c=");
    SWO_LogWriteI32(value2);
    SWO_LogWrite("\r\n");
#else
    (void)module;
    (void)event;
    (void)value0;
    (void)value1;
    (void)value2;
#endif
}

/* 事件宏：保留调用点开销很低，便于按模块开关现场诊断输出。 */
#define SWO_LOG_BOOT_EVENT(event, a, b, c) \
    do { if (SWO_LOG_BOOT_ENABLE != 0U) { SWO_LogEvent("BOOT", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_SYS_EVENT(event, a, b, c) \
    do { if (SWO_LOG_SYS_CTRL_ENABLE != 0U) { SWO_LogEvent("SYS", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_PROT_EVENT(event, a, b, c) \
    do { if (SWO_LOG_PROTECT_ENABLE != 0U) { SWO_LogEvent("PROT", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_PROT_COMPARE_EVENT(event, a, b, c) \
    do { if (SWO_LOG_PROTECT_COMPARE_ENABLE != 0U) { SWO_LogEvent("PCMP", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_DCDC_EVENT(event, a, b, c) \
    do { if (SWO_LOG_DCDC_ENABLE != 0U) { SWO_LogEvent("DCDC", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_MODBUS_EVENT(event, a, b, c) \
    do { if (SWO_LOG_MODBUS_ENABLE != 0U) { SWO_LogEvent("MODBUS", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_ADC_EVENT(event, a, b, c) \
    do { if (SWO_LOG_ADC_ENABLE != 0U) { SWO_LogEvent("ADC", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_TEMP_EVENT(event, a, b, c) \
    do { if (SWO_LOG_TEMP_ENABLE != 0U) { SWO_LogEvent("TEMP", (event), (uint32_t)(a), (uint32_t)(b), (uint32_t)(c)); } } while (0)

#define SWO_LOG_SENSOR_EVENT(event, a, b, c) \
    do { if (SWO_LOG_SENSOR_ENABLE != 0U) { SWO_LogEventI32("SENS", (event), (int32_t)(a), (int32_t)(b), (int32_t)(c)); } } while (0)

#ifdef __cplusplus
}
#endif

#endif /* SWO_LOG_H */
