/**
 * @file boot_main.c
 * @brief 实现 NTP012 Bootloader v1 主流程和最小硬件初始化。
 *
 * Bootloader 上电后初始化 HAL、GPIO、USART1/485 和升级模块；随后先处理复制中断恢复，
 * 再在短等待窗口内接收 485 升级命令。无升级标志且 App 有效时跳转到 0x08010000。
 * 本文件不初始化 ADC、CAN、DCDC、风扇或阀，避免升级阶段影响业务控制。
 */

#include "boot_modbus.h"
#include "boot_upgrade.h"

#include <string.h>

/* Bootloader 普通启动等待时间：无升级主机通信时，超过该时间跳转 App。 */
#define BOOT_WAIT_APP_MS 2000U

/* App 复位向量偏移：向量表第 2 个 32 位字为 Reset_Handler。 */
#define BOOT_APP_RESET_VECTOR_OFFSET 4U

/* 485 方向脚：PA11，高电平发送，低电平接收。 */
#define BOOT_RS485_DIR_PIN GPIO_PIN_11

/* USART1 TX 引脚：PA9。 */
#define BOOT_USART1_TX_PIN GPIO_PIN_9

/* USART1 RX 引脚：PA10。 */
#define BOOT_USART1_RX_PIN GPIO_PIN_10

/* USART1 TX/RX 复用功能：STM32F407 USART1 使用 AF7。 */
#define BOOT_USART1_AF GPIO_AF7_USART1

/* Bootloader USART1 波特率：第一版与当前 UI/485 默认 9600 保持一致。 */
#define BOOT_USART1_BAUD 9600U

/* NVIC 中断寄存器组数：STM32F407 Cortex-M4 使用 8 组 32 位中断使能/挂起寄存器。 */
#define BOOT_NVIC_REG_COUNT 8U

/* NVIC 清除掩码：写 1 清除对应中断使能或挂起状态。 */
#define BOOT_NVIC_CLEAR_MASK 0xFFFFFFFFUL

/* Bootloader 运行所需 USART1 句柄。 */
static UART_HandleTypeDef gBootUart1;

/**
 * @brief App 入口函数指针类型。
 *
 * Bootloader 跳转前会先设置 MSP 和 VTOR，再调用该入口。
 */
typedef void (*BootAppEntry)(void);

/**
 * @brief Bootloader 错误停机。
 * @param 无。
 * @return 无。
 * @note 第一版没有屏幕和复杂诊断，严重初始化错误时停在死循环等待重新烧录。
 */
static void BootErrorStop(void)
{
    __disable_irq();
    while (1)
    {
        /* 初始化失败时不继续跳转，避免在硬件未知状态下运行 App。 */
    }
}

/**
 * @brief 初始化 Bootloader 需要的 GPIO。
 * @param 无。
 * @return 无。
 * @note 只配置 USART1 TX/RX 和 RS485 方向脚，其他业务 IO 留给 App 初始化。
 */
static void BootGpioInit(void)
{
    GPIO_InitTypeDef gpioInit;

    __HAL_RCC_GPIOA_CLK_ENABLE();

    (void)memset(&gpioInit, 0, sizeof(gpioInit));
    gpioInit.Pin = BOOT_USART1_TX_PIN | BOOT_USART1_RX_PIN;
    gpioInit.Mode = GPIO_MODE_AF_PP;
    gpioInit.Pull = GPIO_PULLUP;
    gpioInit.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpioInit.Alternate = BOOT_USART1_AF;
    HAL_GPIO_Init(GPIOA, &gpioInit);

    (void)memset(&gpioInit, 0, sizeof(gpioInit));
    gpioInit.Pin = BOOT_RS485_DIR_PIN;
    gpioInit.Mode = GPIO_MODE_OUTPUT_PP;
    gpioInit.Pull = GPIO_NOPULL;
    gpioInit.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpioInit);

    /* 默认保持接收方向，避免 Bootloader 上电时抢占 485 总线。 */
    HAL_GPIO_WritePin(GPIOA, BOOT_RS485_DIR_PIN, GPIO_PIN_RESET);
}

/**
 * @brief 初始化 Bootloader USART1。
 * @param 无。
 * @return 无。
 * @note 使用阻塞轮询收发，第一版不启用 DMA 和中断，降低 Bootloader 复杂度。
 */
static void BootUartInit(void)
{
    __HAL_RCC_USART1_CLK_ENABLE();

    (void)memset(&gBootUart1, 0, sizeof(gBootUart1));
    gBootUart1.Instance = USART1;
    gBootUart1.Init.BaudRate = BOOT_USART1_BAUD;
    gBootUart1.Init.WordLength = UART_WORDLENGTH_8B;
    gBootUart1.Init.StopBits = UART_STOPBITS_1;
    gBootUart1.Init.Parity = UART_PARITY_NONE;
    gBootUart1.Init.Mode = UART_MODE_TX_RX;
    gBootUart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    gBootUart1.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&gBootUart1) != HAL_OK)
    {
        BootErrorStop();
    }
}

/**
 * @brief 关闭并清理 NVIC 中断状态。
 * @param 无。
 * @return 无。
 * @note 跳转 App 前必须清掉 Bootloader 遗留的中断使能和挂起位，避免 App 刚切向量表就进入旧中断现场。
 */
static void BootStopIrq(void)
{
    uint32_t index;

    __disable_irq();

    for (index = 0U; index < BOOT_NVIC_REG_COUNT; index++)
    {
        /* 逐组关闭外设中断，并清除已经挂起但尚未响应的中断。 */
        NVIC->ICER[index] = BOOT_NVIC_CLEAR_MASK;
        NVIC->ICPR[index] = BOOT_NVIC_CLEAR_MASK;
    }
}

/**
 * @brief 跳转到 App 运行区。
 * @param 无。
 * @return 无。
 * @note 跳转前关闭中断、反初始化 HAL，并切换 VTOR/MSP，确保 App 从自己的向量表启动。
 */
static void BootJumpApp(void)
{
    uint32_t appStack = *((const uint32_t *)BOOT_APP_ADDR);
    uint32_t appReset = *((const uint32_t *)(BOOT_APP_ADDR + BOOT_APP_RESET_VECTOR_OFFSET));
    BootAppEntry appEntry = (BootAppEntry)appReset;

    /* 跳转前先关总中断和外设中断，避免收尾期间再进入 Bootloader 中断。 */
    BootStopIrq();

    /* 释放 Bootloader 用过的最小外设，App 进入 main 后会重新初始化自己的外设。 */
    (void)HAL_UART_DeInit(&gBootUart1);
    (void)HAL_RCC_DeInit();
    (void)HAL_DeInit();

    /* HAL 收尾后再清一次挂起位，防止反初始化阶段留下新的挂起中断。 */
    BootStopIrq();

    /* SysTick 属于内核外设，HAL_DeInit 后仍显式关闭，避免跳转瞬间触发节拍中断。 */
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;

    SCB->VTOR = BOOT_APP_ADDR;
    __DSB();
    __ISB();

    __set_MSP(appStack);
    appEntry();
}

/**
 * @brief Bootloader 程序入口。
 * @param 无。
 * @return int，正常不会返回。
 * @note 无升级标志时等待短时间后跳 App；有强制升级或下载中状态时停留等待 485 命令。
 */
int main(void)
{
    uint32_t bootStartTick;

    HAL_Init();
    BootGpioInit();
    BootUartInit();
    UpgradeInit();
    BootModbusInit(&gBootUart1);

    bootStartTick = HAL_GetTick();

    while (1)
    {
        uint32_t nowTick;
        BootUpgradeInfo info;

        BootModbusTask();

        /* 复制中断或 CRC 已通过后，在主循环中完成复制，避免 END 命令响应被长时间阻塞。 */
        (void)UpgradeResumeIfNeeded();

        (void)memset(&info, 0, sizeof(info));
        UpgradeStatus(&info);

        if (UpgradeCanJumpApp() != false)
        {
            nowTick = HAL_GetTick();
            if ((info.state == (uint32_t)kBootStateAppValid) ||
                ((nowTick - bootStartTick) >= BOOT_WAIT_APP_MS))
            {
                BootJumpApp();
            }
        }
    }
}
