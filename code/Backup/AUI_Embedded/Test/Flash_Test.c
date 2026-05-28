/* Includes ------------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"
#include "main.h"

#if MOUDLE_TEST_ENABLE

/* Basic macro definitions ---------------------------------------------------------*/
#define FLASH_SECTOR_7_BASE_TTEST 0x08060000  
#define FLASH_SECTOR_SIZE_TEST   0x20000     // 128KB
#define TEST_DATA_LENGTH_TEST    256

/* Test Funcation ------------------------------------------------------------------*/
//	Unlock FLASH
HAL_StatusTypeDef FLASH_Unlock_Test(void)
{
	HAL_FLASH_Unlock();
	return HAL_OK;
}

//	Lock FLASH  
HAL_StatusTypeDef FLASH_Lock_Test(void)
{
	HAL_FLASH_Lock();
	return HAL_OK;
}

//	Erase Sector 7
HAL_StatusTypeDef FLASH_EraseSector7_Test(void)
{
	FLASH_EraseInitTypeDef EraseInitStruct;
	uint32_t SectorError = 0;
	
	FLASH_WaitForLastOperation(50000);

	// Config Erase vlaue
	EraseInitStruct.TypeErase = FLASH_TYPEERASE_SECTORS;
	EraseInitStruct.VoltageRange = FLASH_VOLTAGE_RANGE_3;
	EraseInitStruct.Sector = FLASH_SECTOR_7;
	EraseInitStruct.NbSectors = 1;  // Erase only one

	// Start Erase
	if (HAL_FLASHEx_Erase(&EraseInitStruct, &SectorError) != HAL_OK)
	{
		return HAL_ERROR;
	}

	FLASH_WaitForLastOperation(50000);
	return HAL_OK;
}

//	Write Uint32_t data
HAL_StatusTypeDef FLASH_WriteData_Test(uint32_t address, uint32_t *data, uint32_t length)
{
	uint32_t i;

	if (address < FLASH_SECTOR_7_BASE_TTEST || 
	address >= (FLASH_SECTOR_7_BASE_TTEST + FLASH_SECTOR_SIZE_TEST))
	{
		return HAL_ERROR;
	}

	FLASH_WaitForLastOperation(50000);
	for (i = 0; i < length; i++)
	{
		if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address, data[i]) != HAL_OK)
		{
			return HAL_ERROR;
		}
		address += 4;
	}

	return HAL_OK;
}

//	Read Uint32_t data
void FLASH_ReadData_Test(uint32_t address, uint32_t *data, uint32_t length)
{
	uint32_t i;

	for (i = 0; i < length; i++)
	{
		data[i] = *(__IO uint32_t*)address;
		address += 4;
	}
}

// FLASH Test
uint32_t FLASH_Test_Sector7(void)
{
	uint32_t write_data[TEST_DATA_LENGTH_TEST];
	uint32_t read_data[TEST_DATA_LENGTH_TEST];
	uint32_t i;
	uint32_t test_address = FLASH_SECTOR_7_BASE_TTEST;

	for (i = 0; i < TEST_DATA_LENGTH_TEST; i++)
	{
		write_data[i] = 0x12345678 + i;  // ??????
	}

	__disable_irq();

	FLASH_ReadData_Test(test_address, read_data, TEST_DATA_LENGTH_TEST);

	// Unlock FLASH
	if (FLASH_Unlock_Test() != HAL_OK)
	{
		__enable_irq();
		return 1;
	}

	// Erase Sector7
	if (FLASH_EraseSector7_Test() != HAL_OK)
	{
		__enable_irq();
		return 2;
	}

	// Start Write Data
	if (FLASH_WriteData_Test(test_address, write_data, TEST_DATA_LENGTH_TEST) != HAL_OK)
	{
		__enable_irq();
		return 3;
	}

	// Lock FLASH
	if(FLASH_Lock_Test() != HAL_OK)
	{
		__enable_irq();
		return 4;
	}

	// Read Flash Data
	FLASH_ReadData_Test(test_address, read_data, TEST_DATA_LENGTH_TEST);

	// Data Cheak
	uint32_t error_count = 0;

	for (i = 0; i < TEST_DATA_LENGTH_TEST; i++)
	{
		if (write_data[i] != read_data[i])
		{
			error_count++;
		}
	}

	memset(read_data,0,TEST_DATA_LENGTH_TEST);
	
	if (error_count == 0)
	{
		__enable_irq();
		return 0;
	}
	else
	{
		__enable_irq();
		return error_count;
	}
}

#endif
