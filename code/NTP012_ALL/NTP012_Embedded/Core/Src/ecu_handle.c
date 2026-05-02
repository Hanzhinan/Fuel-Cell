#include "ecu_handle.h"
#include "dcConfig.h"
#include "debug_protocol.h"

static ParseState current_state = WAIT_HEADER1;
static SerialFrame current_frame, process_frame, send_frame;
static uint16_t data_index = 0;
static uint8_t calculated_checksum = 0;
uint8_t bms_recvFlag = 0;

uint8_t HwVer[3]={3,2,1};

HAL_StatusTypeDef SendResponse_IT(uint8_t command, uint8_t *data, uint8_t length)
{
    static uint8_t tx_buffer[300]; // ��̬����������С����ʵ���������
    uint8_t checksum = H2BMS_Addr + command + length;

    // ����֡����
    tx_buffer[0] = 0xAA;       // ֡ͷ1
    tx_buffer[1] = 0x55;       // ֡ͷ2
    tx_buffer[2] = H2BMS_Addr; // ��ַ
    tx_buffer[3] = command;    // ����
    tx_buffer[4] = length;     // ���ݳ���

    // ������ݲ�����У���
    for (int i = 0; i < length; i++)
    {
        tx_buffer[5 + i] = data[i];
        checksum += data[i];
    }

    tx_buffer[5 + length] = checksum; // У���

    return RS485_SendResponse_IT(tx_buffer,6 + length);
}

void SerialProtocol_Reset(void)
{
    current_state = WAIT_HEADER1;
    data_index = 0;
    calculated_checksum = 0;
    memset(&current_frame, 0, sizeof(SerialFrame));
}

char FCU_Info[17];  // ȷ���㹻��Ļ�����

void build_fcu_info(void) {
    sprintf(FCU_Info, "%s%s%s%s%s%s",FCU_Type, FCU_hardwareVer, FCU_wakeup, FCU_dclType, FCU_softwareTime, FCU_softwareVer);
}

void HyBMS_Callback(void)
{
    uint8_t length = 0;
	uint16_t temp;
    static uint8_t tx_buffer[255];
    if (process_frame.address == H2BMS_Addr)
    {
        memset(&send_frame, 0, sizeof(SerialFrame));
        switch (process_frame.command)
        {
        case 0x15:
            memcpy(&BAT_baseInfo.manufacturer, &"BMS_manufacturer",
                   strlen("BMS_manufacturer") > 16 ? 16 : strlen("BMS_manufacturer"));

            memcpy(&BAT_baseInfo.model, &"BMS_model", strlen("BMS_model") > 16 ? 16 : strlen("BMS_model"));

			memcpy(&BAT_baseInfo.SN, &"BMS_SN1234567890",
                   strlen("BMS_SN1234567890") > 16 ? 16 : strlen("BMS_SN1234567890"));

			memcpy(&BAT_baseInfo.hardwareVer, &"hardwareVer",
                   strlen("hardwareVer") > 4 ? 4 : strlen("hardwareVer"));

            memcpy(&BAT_baseInfo.softwareVer, &"V104",
                   strlen("V104") > 4 ? 4 : strlen("V104"));
            

            memcpy(&tx_buffer[length], &BAT_baseInfo.manufacturer, 60);
            length += 60;
			SendResponse_IT(process_frame.command, tx_buffer, length);
            break;

        case 0x16:
            if(DCDC_Voltage_IN >= 0)
            {
                BAT_realtimeInfo.OutVoltage = (uint16_t)(DCDC_Voltage_IN * 10);
            }
            else
            {
                BAT_realtimeInfo.OutVoltage = 0;
            }
            if(DCDC_Current_IN >= 0)
            {
                BAT_realtimeInfo.OutCurrent = (uint16_t)(DCDC_Current_IN * 10);
                BAT_realtimeInfo.DcOutCurrent = (uint16_t)(DCDC_Current_IN * DCDC_Voltage_IN / DCDC_Voltage_OUT *10);
            }
            else
            {
                BAT_realtimeInfo.OutCurrent = 0;
                BAT_realtimeInfo.DcOutCurrent = 0;
            }
			BAT_realtimeInfo.Temperature = Pile_Temperature;
            if(DCDC_Voltage_OUT >= 0)
                BAT_realtimeInfo.DcOutVoltage = (uint16_t)(DCDC_Voltage_OUT * 10);
            else
                BAT_realtimeInfo.DcOutVoltage = 0;
			
			memcpy(&tx_buffer[length], &BAT_realtimeInfo.systemState , 4);
			length += 4;
			
			temp = __REV16(BAT_realtimeInfo.OutVoltage);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
		
			temp = __REV16(BAT_realtimeInfo.OutCurrent);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
		
			temp = __REV16(BAT_realtimeInfo.DcErrFlag);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
		
			temp = __REV16(BAT_realtimeInfo.FcuErrCode);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
		
			temp = __REV16(BAT_realtimeInfo.DcOutVoltage);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
			
			temp = __REV16(BAT_realtimeInfo.DcOutCurrent);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
			
			temp = __REV16(BAT_realtimeInfo.Temperature);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;
			
			temp = __REV16(BAT_realtimeInfo.H2Concentration);
			memcpy(&tx_buffer[length], &temp , 2);
			length += 2;

            tx_buffer[length] = ((uint16_t)inH2Pressure) >> 8;
            
            tx_buffer[length + 1] = ((uint16_t)inH2Pressure) & 0xFF;
			
			length += 8;
			SendResponse_IT(process_frame.command, tx_buffer, length);
            break;

		case 0x17:
			if(1 == process_frame.data[0])
			{
				FLASH_Erase(ADDR_FLASH_SECTOR_7);
				//				Change_updataFlag(4);					//FIXEME:
				NVIC_SystemReset();
			}
			else
			{
				tx_buffer[0] = 1;
				tx_buffer[1] = 0;
				tx_buffer[2] = 0;
				SendResponse_IT(process_frame.command, tx_buffer, 3);
			}
			
			break;

        case 0x1E:
            BAT_realtimeInfo.Hy_TotalWh = 0;
            flash_helper_update();
            tx_buffer[0] = 0;
            length = 1;
			SendResponse_IT(process_frame.command, tx_buffer, length);
            break;


        case DEBUG_PROTOCOL_CMD_DIAGNOSTIC:
            length = DebugBuildDiagnosticPayload(tx_buffer, sizeof(tx_buffer));
            if (length != 0U)
            {
                SendResponse_IT(process_frame.command, tx_buffer, length);
            }
            break;
        default:
            break;
        }
        
        memset(&process_frame, 0, sizeof(SerialFrame));
        memset(tx_buffer, 0, 255);
    }
	else if (process_frame.address == MOTOR_Addr)
	{
        if(process_frame.command == 0x11 && process_frame.length > 0)
		{
			motor_vol = (process_frame.data[4]<<8)+process_frame.data[5];
            motor_cur = (process_frame.data[6]<<8)+process_frame.data[7];
		}
		if(process_frame.command == 0x17)
		{
			if(BAT_realtimeInfo.systemStatus == SYSTEM_STANDBY)
                System_Start = 1;
		}
		memset(&process_frame, 0, sizeof(SerialFrame));
        memset(tx_buffer, 0, 255);
	}
	else if(process_frame.address == FCU_Addr)
	{
		if(process_frame.command == 0 && process_frame.length == 0)
		{
			build_fcu_info();
			RS485_SendResponse_IT((uint8_t *)FCU_Info,strlen(FCU_Info));
		}
		memset(&process_frame, 0, sizeof(SerialFrame));
	}
}

void SerialProtocol_ProcessByte(uint8_t byte)
{
    switch (current_state)
    {
    case WAIT_HEADER1:
        if (byte == 0xAA)
        {
            current_state = WAIT_HEADER2;
        }
        break;

    case WAIT_HEADER2:
        if (byte == 0x55)
        {
            current_state = WAIT_ADDRESS;
        }
        else
        {
            current_state = WAIT_HEADER1;
        }
        break;

    case WAIT_ADDRESS:
        if ((byte == H2BMS_Addr) || (byte == MOTOR_Addr) || (byte == FCU_Addr))
        {
            current_frame.address = byte;
            calculated_checksum = byte;
            current_state = WAIT_COMMAND;
        }
        else
        {
            current_state = WAIT_HEADER1;
        }
        break;

    case WAIT_COMMAND:
        current_frame.command = byte;
        calculated_checksum += byte;
        current_state = WAIT_LENGTH;
        break;

    case WAIT_LENGTH:
        current_frame.length = byte;
        calculated_checksum += byte;

        if (byte == 0)
        {
            current_state = WAIT_CHECKSUM;
        }
        else
        {
            current_state = WAIT_DATA;
        }
        break;

    case WAIT_DATA:
        current_frame.data[data_index++] = byte;
        calculated_checksum += byte;

        if (data_index >= current_frame.length)
        {
            current_state = WAIT_CHECKSUM;
        }
        break;

    case WAIT_CHECKSUM:
        current_frame.checksum = byte;

        // ��֤У���
        if (calculated_checksum == byte)
        {
            memcpy(&process_frame, &current_frame, sizeof(SerialFrame));
        }
        SerialProtocol_Reset();
        break;

    default:
        SerialProtocol_Reset();
        break;
    }
}

