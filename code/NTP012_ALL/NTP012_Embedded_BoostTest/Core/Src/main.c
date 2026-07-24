/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : 主程序入口，负责初始化系统时钟、GPIO、ADC、定时器、通信和应用任务。
 *                   DCDC 相关 ADC 初始化顺序为：先初始化 ADC2 原有 DMA 采样，再初始化 ADC3 PWM 定相诊断采样；
 *                   ADC3 仅用于输入电流同步采样验证，不参与当前 DCDC 控制和保护。
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2025 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "dma.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"
#include "sys_ctrl.h"
#include "ModbusRTU_handle.h"
#include "can_transport.h"
#include "control_command.h"
#include "control_state_machine.h"
#include "temperature_control.h"
#include "param_store.h"
#include "System_Data.h"
#include "swo_log.h"
#define MAIN_ADC_SLOW_PERIOD_MS 100U

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "ADC_Driver.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void SystemClock_Config_HSI_Fallback(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
volatile uint16_t err_cunt = 0;
// 实例化全局数据
System_Interface_t g_sys_data = {0};

/* USER CODE END 0 */
extern uint8_t DCDC_Test_Contrl_Flag;
extern void DCDC_Contrl_Test(uint8_t state);
extern HAL_StatusTypeDef RS485_SendResponse_IT(uint8_t *data, uint8_t length);
extern void DCDC_System_Init(void);
/* 系统实时信息、氢气控制状态和诊断模块初始化入口，由 sys_ctrl.c 实现。 */
extern void Init_BAT_Info(void);
/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void)
{

  /* USER CODE BEGIN 1 */
  uint32_t lastAdcSlowTickMs = 0U;
  const ParamData *paramData = NULL;

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();
  /*
   * Bootloader 跳转 App 前会关闭总中断；App 接管后必须主动打开，
   * 否则 SysTick、UART/DMA、CAN 等中断不会恢复。直接烧录 App 时重复打开无副作用。
   */
  __enable_irq();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  //  SystemClock_Config_HSI_Fallback();
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  SWO_LogInit();
  SWO_LOG_BOOT_EVENT("boot", SystemCoreClock, HAL_RCC_GetHCLKFreq(), 0U);
  /* 统一命令调度层先初始化；动作命令由状态机消费，参数命令仍先缓存验证。 */
  ControlCommand_Init();
  /* 在线标定参数第一阶段只加载 RAM 默认值，不读取 Flash，也不改变当前控制行为。 */
  ParamInitDefault();
  paramData = ParamGetAll();
  /* CAN 只初始化新的传输自检链路，不恢复旧 host/ecu/bms 协议，避免 CAN 报文改写运行参数。 */
  CanTransportInit();
  MX_DMA_Init();
  MX_USART1_UART_Init();
  MX_ADC1_Init();
  MX_TIM6_Init();
  MX_TIM1_Init();
  MX_TIM3_Init();
  MX_TIM5_Init();
  MX_ADC2_Init();
  MX_ADC3_Init(); /* 初始化 ADC3 输入电流定相采样链路；只用于 SWO 对比 ADC2/ADC3 噪声，不改变 DCDC 控制输入。 */
  /* USER CODE BEGIN 2 */
  ADC_Processor_Init();

  /*
   * 持久化暂不参与当前版本，Init_BAT_Info() 直接加载固定默认运行参数。
   * Init_BAT_Info() 会清空 BAT_realtimeInfo，因此必须先调用它，再设置上电自检状态。
   */
  Init_BAT_Info();
  /* USER CODE END 2 */
  // SerialProtocol_Reset();
  SystemBootSelfTest();
  ModbusRTU_Simple_Init(0x01);
  /* 上电默认风扇占空比来自参数表，默认仍为 30%，PWM 输出统一走温控模块。 */
  if (paramData != NULL)
  {
    TempCtrlSetFanDuty(paramData->bootFanDutyPct);
  }
  else
  {
    /* 参数表异常时使用默认参数兜底，避免停止 PWM 后硬件默认电平导致风扇全速。 */
    TempCtrlSetFanDuty(kParamDefault.bootFanDutyPct);
  }

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  DCDC_System_Init();
  HAL_Delay(1);
  lastAdcSlowTickMs = HAL_GetTick();
  StateMachineRuntimeInit(); // 初始化 10ms 跟跑层，旧状态机仍由内部 System_StatusSW() 执行

  while (1)
  {
    /* USER CODE BEGIN 3 */
    uint32_t nowTickMs = HAL_GetTick();

    if ((nowTickMs - lastAdcSlowTickMs) >= MAIN_ADC_SLOW_PERIOD_MS)
    {
      lastAdcSlowTickMs = nowTickMs;
      ADC_Process_SystemSlowData();
    }
    StateMachineStep10ms(); // 固定 10ms 调度旧状态机，并同步诊断状态镜像

    /* CAN 自检任务只低频输出接收统计，不解析业务命令，避免 CANoe 联调影响系统控制。 */
    CanTransportTask(nowTickMs);

    update_system_data();
    /* 函数名沿用旧 HyBMS，当前实现是 Modbus RTU 主循环处理入口，不能随旧 CAN 一起关闭。 */
    HyBMS_Simple_Callback();
  }
  /* USER CODE END 3 */
}

/**
 * @brief System Clock Configuration
 * @retval None
 */
void SystemClock_Config_HSI_Fallback(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure power */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** 使用HSI作为时钟源 */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;

  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** 配置时钟 */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
   */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
   * in the RCC_OscInitTypeDef structure.
   */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 168;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
   */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
void SystemClock_STOPConfig(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
   */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
   * in the RCC_OscInitTypeDef structure.
   */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
  while (!__HAL_RCC_GET_FLAG(RCC_FLAG_HSERDY))
    ; // 等待 HSE 稳定

  /** Initializes the CPU, AHB and APB buses clocks
   */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSE;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}
/* USER CODE END 4 */

/**
 * @brief  This function is executed in case of error occurrence.
 * @retval None
 */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
    err_cunt++;
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
 * @brief  Reports the name of the source file and the source line number
 *         where the assert_param error has occurred.
 * @param  file: pointer to the source file name
 * @param  line: assert_param error line source number
 * @retval None
 */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
