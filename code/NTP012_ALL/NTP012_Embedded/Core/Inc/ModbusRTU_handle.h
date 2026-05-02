#ifndef __MODBUSRTU_HANDLE_H__
#define __MODBUSRTU_HANDLE_H__

#include <string.h>

#include "dcdc.h"
#include "gpio.h"
#include "stm32f4xx_hal.h"
#include "stmflash.h"
#include "sys_config.h"
#include "sys_ctrl.h"
#include "tim.h"
#include "usart.h"
#include "flash_helper.h"

/* ï¿½Ä´ï¿½ï¿½ï¿½ï¿½ï¿½Ö·ï¿½ï¿½ï¿½ï¿½ */
#define REG_SYS_CONTROL          0x0000  // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
#define REG_SYS_REQUEST_POWER    0x0001  // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
/* ï¿½Ä´ï¿½ï¿½ï¿½ï¿½ï¿½Ö·ï¿½ï¿½ï¿½ï¿½ (ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½)*/
#define REG_INLET_VALVE_CONTRL   0x0002  // ï¿½ï¿½ï¿½â·§ï¿½ï¿½ï¿½ï¿½
#define REG_EXHAUST_VALVE_CONTRL 0x0003  // ï¿½ï¿½ï¿½â·§ï¿½ï¿½ï¿½ï¿½
#define REG_FAN_CONTRL			 0x0004  // ï¿½ï¿½ï¿½È¿ï¿½ï¿½ï¿½
#define REG_DCDC_CONTRL			 0x0005  // DCDCï¿½ï¿½ï¿½ï¿½

#define REG_SYS_STATUS           0x0000  // ÏµÍ³ï¿½ï¿½ï¿½ï¿½×´Ì¬
#define REG_FAULT_LEVEL          0x0001  // ï¿½ï¿½ï¿½ÏµÈ¼ï¿½
#define REG_OUTPUT_POWER         0x0002  // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿?
#define REG_SYS_VOLTAGE          0x0003  // ÏµÍ³ï¿½ï¿½Ñ¹
#define REG_SYS_CURRENT          0x0004  // ÏµÍ³ï¿½ï¿½ï¿½ï¿½
#define REG_STACK_VOLTAGE        0x0005  // ï¿½ï¿½Ñµï¿½Ñ?
#define REG_STACK_CURRENT        0x0006  // ï¿½ï¿½Ñµï¿½ï¿½ï¿?
#define REG_STACK_TEMP           0x0007  // ï¿½ï¿½ï¿½ï¿½Â¶ï¿?
#define REG_HYDROGEN_PRESSURE    0x0008  // ï¿½ï¿½ï¿½ï¿½Ñ¹ï¿½ï¿½
#define REG_FAN_OPENING          0x0009  // ï¿½ï¿½ï¿½È¿ï¿½ï¿½ï¿½
#define REG_BLOWER_OPENING       0x000A  // ï¿½Ä·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿?
#define REG_INLET_VALVE_STAT     0x000B  // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½×´Ì¬
#define REG_EXHAUST_VALVE_STAT   0x000C  // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½×´Ì¬
#define REG_FAULT_CODE1          0x000D  // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½1-1
#define REG_FAULT_CODE2          0x000E  // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½1-2

/* Õï¶ÏÊäÈë¼Ä´æÆ÷Çø£º0x0000~0x000E ±£³Ö¾ÉÍøÒ³¼æÈÝ£¬0x000F ±£Áô£¬0x0010 ÆðÐÂÔöÕï¶Ï×Ö¶Î¡£ */
#define REG_DIAG_PAYLOAD_VERSION         0x0010U  // Õï¶Ï¼Ä´æÆ÷°æ±¾ºÅ£¬µ±Ç°¹Ì¶¨Îª 1
#define REG_DIAG_CURRENT_STATUS          0x0011U  // µ±Ç°¾É SYSTEM_* ×´Ì¬
#define REG_DIAG_LAST_STATUS             0x0012U  // ÉÏÒ»´Î¾É SYSTEM_* ×´Ì¬
#define REG_DIAG_ACTIVE_BUG_NUMBER       0x0013U  // µ±Ç°ÕýÔÚÉúÐ§µÄ´íÎóÂë
#define REG_DIAG_LAST_BUG_NUMBER         0x0014U  // ×î½üÒ»´ÎÊÂ¼þ¼ÇÂ¼µÄ´íÎóÂë
#define REG_DIAG_DCDC_FAULT_CODE         0x0015U  // DCDC µ±Ç°¹ÊÕÏÂë
#define REG_DIAG_SEVERITY                0x0016U  // ×î½üÒ»´ÎÊÂ¼þµÈ¼¶£¬0 ÎÞÊÂ¼þ£¬1 ¸æ¾¯£¬2 ±£»¤
#define REG_DIAG_PROTECT_ID              0x0017U  // ×î½üÒ»´Î±£»¤À´Ô´±àºÅ
#define REG_DIAG_TRIGGER_COUNT           0x0018U  // ÉÏµçºóÕï¶ÏÊÂ¼þÀÛ¼Æ´ÎÊý
#define REG_DIAG_TICK_HIGH               0x0019U  // ×î½üÒ»´ÎÊÂ¼þÊ±¼ä´Á¸ß 16 Î»£¬µ¥Î» ms
#define REG_DIAG_TICK_LOW                0x001AU  // ×î½üÒ»´ÎÊÂ¼þÊ±¼ä´ÁµÍ 16 Î»£¬µ¥Î» ms
#define REG_DIAG_PILE_VOLTAGE_10X        0x001BU  // ÊÂ¼þ¿ìÕÕµç¶ÑÊäÈëµçÑ¹£¬µ¥Î» 0.1V
#define REG_DIAG_PILE_CURRENT_10X        0x001CU  // ÊÂ¼þ¿ìÕÕµç¶ÑÊäÈëµçÁ÷£¬µ¥Î» 0.1A
#define REG_DIAG_DC_VOLTAGE_10X          0x001DU  // ÊÂ¼þ¿ìÕÕ DCDC Êä³öµçÑ¹£¬µ¥Î» 0.1V
#define REG_DIAG_DC_CURRENT_10X          0x001EU  // ÊÂ¼þ¿ìÕÕ DCDC Êä³öµçÁ÷£¬µ¥Î» 0.1A
#define REG_DIAG_PILE_TEMP_C             0x001FU  // ÊÂ¼þ¿ìÕÕµç¶ÑÎÂ¶È£¬int16£¬µ¥Î» C
#define REG_DIAG_DC_TEMP_C               0x0020U  // ÊÂ¼þ¿ìÕÕ DCDC ÎÂ¶È£¬int16£¬µ¥Î» C
#define REG_DIAG_ENV_TEMP_C              0x0021U  // ÊÂ¼þ¿ìÕÕ»·¾³ÎÂ¶È£¬int16£¬µ¥Î» C
#define REG_DIAG_IN_H2_PRESSURE_10X      0x0022U  // ÊÂ¼þ¿ìÕÕ½øÇâÑ¹Á¦£¬µ¥Î» 0.1kPa
#define REG_DIAG_BOTTLE_H2_PRESSURE_10X  0x0023U  // ÊÂ¼þ¿ìÕÕÇâÆ¿Ñ¹Á¦£¬µ¥Î» 0.1kPa
#define REG_DIAG_FAN_DUTY_PCT            0x0024U  // ¸úÅÜ¾µÏñ·çÉÈÕ¼¿Õ±È£¬µ¥Î» %
#define REG_DIAG_VALVE_STATUS_BITS       0x0025U  // ·§ÃÅ¾µÏñÎ»Í¼£¬bit0 ½øÇâ·§£¬bit1 ÅÅÇâ·§
#define REG_DIAG_STATE_MACHINE_STATE     0x0026U  // ÐÂ×´Ì¬»ú¾µÏñ×´Ì¬
#define REG_DIAG_STATE_MACHINE_LAST      0x0027U  // ÐÂ×´Ì¬»úÉÏÒ»´Î¾µÏñ×´Ì¬
#define REG_DIAG_LEGACY_STATUS           0x0028U  // ¾É SYSTEM_* µ±Ç°×´Ì¬¾µÏñ
#define REG_DIAG_LEGACY_LAST_STATUS      0x0029U  // ¾É SYSTEM_* ÉÏÒ»´Î×´Ì¬¾µÏñ
#define REG_DIAG_DCDC_ENABLE             0x002AU  // DCDC ÔËÐÐ¾µÏñ£¬1 ±íÊ¾ÔËÐÐÏà¹Ø½×¶Î
#define REG_DIAG_DCDC_TARGET_VOLTAGE_10X 0x002BU  // DCDC Ä¿±êÊä³öµçÑ¹£¬µ¥Î» 0.1V
#define REG_DIAG_DCDC_TARGET_CURRENT_10X 0x002CU  // DCDC Ä¿±êÏÞÁ÷Öµ£¬µ¥Î» 0.1A
#define MODBUS_INPUT_REGISTER_COUNT      0x002DU  // ÊäÈë¼Ä´æÆ÷×ÜÊýÁ¿£¬µØÖ··¶Î§ 0x0000~0x002C

/* ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ð¡ */
#define MODBUS_RX_BUFFER_SIZE    256
#define MODBUS_TX_BUFFER_SIZE    256
#define MODBUS_MIN_FRAME_LEN     4       // ï¿½ï¿½Ð¡Ö¡ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ö·+ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½+CRC(2)
#define MODBUS_MAX_FRAME_LEN     256
#define MODBUS_MAX_READ_INPUT_REGS MODBUS_INPUT_REGISTER_COUNT // µ¥´Î×î¶à¶ÁÈ¡µÄÊäÈë¼Ä´æÆ÷ÊýÁ¿£¬±ÜÃâÏìÓ¦³¤¶È³¬¹ý»º³åÇø


/* ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½î¶¨ï¿½ï¿½ */
typedef enum {
    CMD_SHUTDOWN = 0x55,        // ï¿½Ø»ï¿½
    CMD_POWERON = 0xAA,         // ï¿½ï¿½ï¿½ï¿½
    CMD_EMERGENCY_STOP = 0xCC,  // ï¿½ï¿½Í£
    CMD_RESET = 0x66            // ï¿½ï¿½Î»
} SystemCommand;

/* ÏµÍ³×´Ì¬ï¿½ï¿½ï¿½ï¿½ */
typedef enum {
    STATUS_INIT = 0,            // ï¿½ï¿½Ê¼ï¿½ï¿½
    STATUS_STANDBY = 1,         // ï¿½ï¿½ï¿½ï¿½
    STATUS_RUNNING = 2,         // ï¿½ï¿½ï¿½ï¿½
    STATUS_FAULT = 3            // ï¿½ï¿½ï¿½ï¿½
} SystemStatus;

/* ï¿½ï¿½ï¿½ÏµÈ¼ï¿½ï¿½ï¿½ï¿½ï¿½ */
typedef enum {
    FAULT_NONE = 0,             // ï¿½Þ¹ï¿½ï¿½ï¿½
    FAULT_WARNING = 1,          // ï¿½æ¾¯
    FAULT_ERROR = 2             // ï¿½ï¿½ï¿½ï¿½
} FaultLevel;

/* ModbusÖ¡ï¿½á¹¹ */
typedef struct {
    uint8_t buffer[MODBUS_RX_BUFFER_SIZE];
    uint16_t length;
    uint8_t slave_address;
    uint8_t function_code;
} ModbusFrame;

/* ÏµÍ³ï¿½ï¿½ï¿½Ý´æ´¢ï¿½á¹¹ */
typedef struct {
    /* ï¿½ï¿½ï¿½Ö¼Ä´ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½É¶ï¿½Ð´ï¿½ï¿½ */
    uint16_t system_control;    // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½
    uint16_t request_power;     // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ (0-3000W)
	
	/* ï¿½ï¿½ï¿½Ö¼Ä´ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½Ð´ï¿½ï¿½ */
	uint16_t inlet_valve_in;
	uint16_t exhaust_valve_in;
	uint16_t fan_ctrl;
	uint16_t dcdc_ctrl;
	
    
    /* ï¿½ï¿½ï¿½ï¿½Ä´ï¿½ï¿½ï¿½ï¿½ï¿½Ö»ï¿½ï¿½ï¿½ï¿?*/
    uint16_t system_status;     // ÏµÍ³ï¿½ï¿½ï¿½ï¿½×´Ì¬
    uint16_t fault_level;       // ï¿½ï¿½ï¿½ÏµÈ¼ï¿½
    uint16_t output_power;      // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿?(0-3500W)
    uint16_t system_voltage;    // ÏµÍ³ï¿½ï¿½Ñ¹ (0.0-999.9V, Êµï¿½ï¿½Öµ*10)
    uint16_t system_current;    // ÏµÍ³ï¿½ï¿½ï¿½ï¿½ (0.0-999.9A, Êµï¿½ï¿½Öµ*10)
    uint16_t stack_voltage;     // ï¿½ï¿½Ñµï¿½Ñ?(0.0-999.9V, Êµï¿½ï¿½Öµ*10)
    uint16_t stack_current;     // ï¿½ï¿½Ñµï¿½ï¿½ï¿?(0.0-999.9A, Êµï¿½ï¿½Öµ*10)
    int16_t stack_temp;         // ï¿½ï¿½ï¿½ï¿½Â¶ï¿?(-40~100ï¿½ï¿½)
    uint16_t hydrogen_pressure; // ï¿½ï¿½ï¿½ï¿½Ñ¹ï¿½ï¿½ (0-100kPa)
    uint16_t fan_opening;       // ï¿½ï¿½ï¿½È¿ï¿½ï¿½ï¿½ (0-100%)
    uint16_t blower_opening;    // ï¿½Ä·ï¿½ï¿½ï¿½ï¿½ï¿½ï¿?(0-100%)
    uint16_t inlet_valve;       // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½×´Ì¬ (0:ï¿½ï¿½ 1:ï¿½ï¿½)
    uint16_t exhaust_valve;     // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½×´Ì¬ (0:ï¿½ï¿½ 1:ï¿½ï¿½)
    uint16_t fault_code1;       // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½1-1
    uint16_t fault_code2;       // ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½1-2
} SystemData;

extern volatile uint8_t modbus_frame_ready;
extern SystemData sys_data;
extern uint8_t modbus_slave_address;

/* ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ */
void ModbusRTU_Simple_Init(uint8_t slave_address);
void SerialProtocol_Simple_ProcessByte(uint8_t byte);
void HyBMS_Simple_Callback(void);
void Modbus_Reset_Rx_Buffer(void);
void update_system_data(void);

#endif
