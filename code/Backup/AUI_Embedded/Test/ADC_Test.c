/* Includes ------------------------------------------------------------------------*/
#include "adc.h"

#if 0

/* Test Funcation ------------------------------------------------------------------*/
// Read the sampling value of the specified channel of ADC1
uint16_t ADC1_ReadChannel_Test(uint32_t channel)
{
	  ADC_ChannelConfTypeDef sConfig = {0};

	  //Basic Config
	  sConfig.Channel = channel;
	  sConfig.Rank = 1;
	  sConfig.SamplingTime = ADC_SAMPLETIME_3CYCLES;
	  
	  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
	  {
			return 0xFFFF; 
	  }
	  

	  HAL_ADC_Start(&hadc1);
	  
	  // Start Sample
	  if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK)
	  {
			uint16_t value = HAL_ADC_GetValue(&hadc1);
			HAL_ADC_Stop(&hadc1);
			return value;
	  }
	  
	  HAL_ADC_Stop(&hadc1);
	  return 0xFFFF; 
}

// Read the sampling value of the specified channel of ADC2
uint16_t ADC2_ReadChannel_Test(uint32_t channel)
{
	  ADC_ChannelConfTypeDef sConfig = {0};

	  // Basic Config
	  sConfig.Channel = channel;
	  sConfig.Rank = 1;
	  sConfig.SamplingTime = ADC_SAMPLETIME_3CYCLES;
	  
	  if (HAL_ADC_ConfigChannel(&hadc2, &sConfig) != HAL_OK)
	  {
			return 0xFFFF; 
	  }
	  

	  HAL_ADC_Start(&hadc2);
	  
	  // Start sample
	  if (HAL_ADC_PollForConversion(&hadc2, 10) == HAL_OK)
	  {
			uint16_t value = HAL_ADC_GetValue(&hadc2);
			HAL_ADC_Stop(&hadc2);
			return value;
	  }
	  
	  HAL_ADC_Stop(&hadc2);
	  return 0xFFFF; 
}

// Read the average sampling value of the specified channel of ADC1
uint16_t ADC1_MultipleConversion_Test(uint32_t channel)
{
	uint32_t sum = 0;

	for (uint8_t i = 0; i < 10; i++)
	{
		uint16_t value = ADC1_ReadChannel_Test(channel);
		if (value != 0xFFFF)
		{
			sum += value;
		}
		HAL_Delay(1);
	}

	return (uint16_t)(sum / 10);
}

// Read the average sampling value of the specified channel of ADC2
uint16_t ADC2_MultipleConversion_Test(uint32_t channel)
{
	uint32_t sum = 0;

	// Airthmetic Mean
	for (uint8_t i = 0; i < 10; i++)
	{
		uint16_t value = ADC2_ReadChannel_Test(channel);
		if (value != 0xFFFF)
		{
			sum += value;
		}
		HAL_Delay(1);
	}

	return (uint16_t)(sum / 10);
}

uint16_t ch0_value , ch1_value ;
float ch0_voltage, ch1_voltage;

// ADC module test function
void ADC_Module_Test(void)
{
	
	//printf("start ADC read test.....\r\n");
    ch0_value = ADC1_MultipleConversion_Test(ADC_CHANNEL_0);
    ch1_value = ADC2_MultipleConversion_Test(ADC_CHANNEL_9);
    
    ch0_voltage = (ch0_value * 3.3f) / 4095.0f;
    ch1_voltage = (ch1_value * 3.3f) / 4095.0f;	
	
	//printf("end ADC read test.....\r\n");
	(void)ch0_voltage;
	(void)ch1_voltage;
	
}

#endif
