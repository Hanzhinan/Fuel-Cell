#ifndef __DCDC__
#define	__DCDC__

#include "stm32f4xx_hal.h"

#define buck_boost_uplimit    560
#define DC_PI_MAX    1100    //最大35A
#define DC_PI_MIN    0      //最小2.5A

#define SYS_PWM_ON     1
#define SYS_PWM_DOWN   2
#define SYS_PWM_OFF    0

#define VOLTAGE_DELTA_THRESH	  2.0f     //突变检测灵敏度	2.0-5.0	值越小对突变越敏感
#define COMPENSATION_GAIN	      10       //补偿强度	0.5-1.2	根据负载惯性调整
//#define FEEDFORWARD_GAIN        5
#define DECAY_FACTOR	          0.9f     //补偿衰减速度	0.7-0.95	值越小衰减越快
#define MAX_COMPENSATION	      50.0f    //最大补偿量	30-80	根据系统最大允许占空比变化设置


typedef enum {
	COMP_IDLE,
	COMP_OVERSHOOT,    // 电压超调状态
	COMP_UNDERSHOOT    // 电压欠调状态
} CompensationState;

typedef enum
{
	SYS_MODE_STANDBY = 0,
	SYS_MODE_NORMAL
}Sys_RunState;

typedef struct {
	CompensationState state;
	float prevVoltage;
	float compensation;
	float voltageSlope;
	uint8_t lockReverse;   // 反向状态锁定标志
	uint8_t loadState;      // 负载状态：0=空载 1=轻载 2=重载
} LoadTransientCompensator;


extern uint16_t ADC_MultiSC_Buff1[7];
extern uint16_t ADC_MultiSC_Buff2[6];

typedef struct
{
	uint8_t UV_IN_val;     
	uint8_t OV_IN_val;     
	uint8_t OC_IN_I_val;   

	uint8_t UV_OUT_val;    
	uint8_t OV_OUT_val;    
	uint8_t OC_OUT_I_val; 

	uint8_t MaxCurrent;	

	float OUT_V_RATIO; 
	float IN_V_RATIO;  
	float OUT_I_RATIO; 
	float IN_I_RATIO; 
	float DCL_V_RATIO;	
	float DC_V_D_RATIO;
	float DC_L_I_RATIO;

	uint16_t Baudrate_can;      
	uint32_t Send_EXID1_can;    
	uint32_t Send_EXID2_can;    
	uint32_t Receive_EXID_can;  

}LIB_param;
extern LIB_param SysDATE;


typedef enum
{
  DCDC_SET_ERROR = 0,
  DCDC_SET_OK
}DCDC_SET_State;

typedef struct          //modify by Alex
{
    //设定KP和KI值和KD值
    float SetKp;
    float SetKi;
    float SetKd;

    float iError;               //本次误差
//    float dError;            //微分误差
//	  float iError_Juge;

	
    float SumError;             //累计误差，增量式不需要a
	  float SumError_LAST;        //上一次累计误差
    float LastError;            //上一次的误差
//	  float output_LAST;            

    float output;               //输出值
    float output_max;           //输出限幅
    float output_min;           //输出限幅
} REAL_PI;


typedef struct          //modify by Alex
{
    float PI_GAIN;
    float PI_ZERO;
    float PI_POLE;
    float inputk;
    float inputk_1;
    float inputk_2;
    float outputk;                //????
    float outputk_1;
    float outputk_2;
    float output_max;           //??????
    float output_min;           //??????
}PI_COMP_t;


enum RUNCONTROL_STATUS
{
    StandBy = 2,
    RampUp = 3,
    RampDown = 4,
    Normal = 5
};


struct SYSTEMRUN_t{
	//enum RUNCONTROL_STATUS run_status;     //当前控制系统运行状态
	float VoltageFB_val;
	float TargetOld_val;          //上一次的目标值
	float Targ_value;             //当前运行系统源值
	float fb_val;                 //当前运行系统源值
	float fb_val_Pro;                 //当前运行系统源值
	float real_set_value;         //当前控制系统目标值  
	float step_val;               //设定的每次梯度变化值
	uint16_t RampDelayCount;      //递减的计数值
	uint16_t step_time;           //目标值变化时间间隔
	float error_min;             
};
extern struct SYSTEMRUN_t  DC_OUT_V_Ctrol;
extern struct SYSTEMRUN_t  DC_IN_I_Ctrol;


enum SYSTEMCONTROL_STATUS
{
    PowerOn = 15,
    Initial = 1,
    SysRun = 2,
    SysPowerOff = 6,
    SystFault = 3
};
   
enum SYSTEMCONTROL_MODE
{
    OpenT1Mode = 1,
    Inductance_I_Ctrl_Mode,
    DC_IN_I_Ctrl_Mode,
    DC_OUT_V_Ctrl_Mode,
    DC_CCLV_Ctrl_Mode,   
};

typedef struct
{
    float DC_OUT_V;
    float DC_OUT_V_LAST;
    float DC_OUT_V_PRO;
  
    float DC_IN_V;
    float DC_IN_V_LAST;
    float DC_IN_V_PRO;	
   
    float DC_IN_I_TOTAL;
    float DC_IN_I_TOTAL_LAST;
    float DC_IN_I_TOTAL_PRO;
	
    float DC_OUT_I_TOTAL;
    float DC_OUT_I_TOTAL_LAST;
    float DC_OUT_I_TOTAL_PRO;
	
	  float DC_OUT_V_D;
    float DC_OUT_V_D_LAST;
    float DC_OUT_V_D_PRO;

	  float DC_L_I;
		float DC_L_I_LAST;
    float DC_L_I_PRO;
		
    int16_t UserSetT1;

    enum SYSTEMCONTROL_MODE syscontrol_mode;       
    enum SYSTEMCONTROL_STATUS System_State;             
    
    unsigned char SYS_PWM_Flag;
  
    unsigned char Fault_num;      
    unsigned char Fault_level;


    float waihuanrealout;

    int16_t System_realOut1;   
	float dclVOL;	
	float dclVOL_PRO;
	float dclVOL_LAST;

	int16_t DC_Temp;

}SYSTEMDATA_t;
extern volatile SYSTEMDATA_t Sys_bronx_data;

struct NTC_Data_Processing{
    uint16_t Volt;
    uint16_t Volt_L;
    uint16_t Rvalue;
    float Cvalue;
    int16_t tempCvalue;
    float CvalueOld;
};

typedef struct
{
    float DC_OUT_V_COEF;
    float DC_OUT_I_COEF;
    float DC_IN_V_COEF;
    float DC_IN_I_COEF;
}DC_SAMPLING_COEF;




#define USER_SET_ERR           0x03  //指令错误
#define OC_OUT_I_TOTAL_ERR     0x04    //输出电流过流
#define OV_OUT_ERR             0x06    //输出过压
#define UV_OUT_ERR             0x07    //输出欠压
#define OC_IN_I_TOTAL_ERR      0x08    //输入电流过流
#define OV_IN_ERR              0x09    //输入过压
#define UV_IN_ERR              0x0A    //输入欠压
#define OT_ERR                 0x0B    //
#define OVER_POWER_ERR         0x0D    //
#define CAN_ERR                0x0E    //
#define OC_IN_Short_ERR        0x15    //输入短路
#define OC_OUT_Short_ERR       0x16    //输出短路
#define UV_DCL_ERR             0x17    //dcl欠压
//0x19 逐波限流

#define UpDataNum 24

#define BYTE0(dwTemp) (unsigned char)(dwTemp & 0xff)
#define BYTE1(dwTemp) (unsigned char)(dwTemp >> 8)
#define BYTE2(dwTemp) (unsigned char)(dwTemp >> 16)



extern uint8_t RecvUpper[8];
extern uint8_t UpData[UpDataNum];
extern uint8_t UnitSwitch, SWJ_FLG, error_clear_flg, TEST_flg;


#endif /* __ADC_H__ */















