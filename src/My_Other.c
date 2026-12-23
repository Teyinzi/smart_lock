/**
 ******************************************************************************
 * @file    My_Other.c
 * @brief   系统层：时钟 / 1ms 时基 / 外部中断（唤醒源）/ 休眠与唤醒
 *
 * 【重要】这个文件里没有锁的业务逻辑，只有"让芯片正常跑起来"的底层代码。
 *         业务逻辑全在 lock_fsm.c，这样分工清楚，改业务不用碰底层。
 ******************************************************************************
 */
#include "My_Other.h"
#include "My_Beep.h"
#include "My_Finger.h"
#include "My_I2C_TCH.h"
#include "My_Motor.h"
#include "My_Usart.h"
#include "config.h"
#include "stm8l15x.h"
#include "stm8l15x_exti.h"
#include "stm8l15x_tim4.h"

/* MOCK_PC：只有在电脑上模拟编译时才定义这个宏（见 CMakeLists.txt）。
   真机用 Cosmic 编译时宏不存在，下面这段完全不参与，不影响固件。 */
#ifdef MOCK_PC
#include <time.h> /* 电脑上没有真定时器，用标准库 clock() 冒充 */
#endif

/* 全局毫秒计数器（中断里 +1） */
volatile uint16_t systick = 0;

/* 两个唤醒标志（中断里置 1） */
volatile uint8_t g_touch_wake_flag = 0;
volatile uint8_t g_finger_wake = 0;

/* ==========================================================================
 * 1. 时钟初始化：打开外部晶振 HSE，并把系统时钟切到 HSE
 * ========================================================================== */
static void CLK_init(void) {
	CLK_HSEConfig(CLK_HSE_ON);							  /* 启动外部晶振 */
	while (CLK_GetFlagStatus(CLK_FLAG_HSERDY) == RESET) { /* 等它稳定（晶振起振要时间） */
	}
	CLK_SYSCLKSourceConfig(CLK_SYSCLKSource_HSE); /* 系统时钟改用 HSE */
	CLK_SYSCLKDivConfig(CLK_SYSCLKDiv_1);		  /* 不分频，就是 16MHz */
}

/* ==========================================================================
 * 2. 1ms 时基：TIM4 每 1ms 进一次中断
 * --------------------------------------------------------------------------
 *   16MHz / 64 分频 = 250kHz，再每数 250 次 = 1kHz = 1ms
 *   分频和计数值都在 config.h 里算好了，改晶振只改那一行
 * ========================================================================== */
static void TIM4_init(void) {
	CLK_PeripheralClockConfig(CLK_Peripheral_TIM4, ENABLE); /* 开 TIM4 时钟 */
	TIM4_DeInit();											/* 先复位，清干净 */
	TIM4_TimeBaseInit(TIM4_PRESCALER, TIM4_PERIOD_REG);		/* 分频 + 计数值 -> 1ms */
	TIM4_ITConfig(TIM4_IT_Update, ENABLE);					/* 允许"计满"中断 */
	ITC_SetSoftwarePriority(TIM4_UPD_OVF_TRG_IRQn, ITC_PriorityLevel_1);
	TIM4_ClearFlag(TIM4_FLAG_Update); /* 清掉一开就进中断的毛病 */
	TIM4_Cmd(ENABLE);				  /* 启动定时器 */
}

/* ==========================================================================
 * 3. 唤醒源：PD1（指纹头被摸）+ PD2（触摸按键被摸）都配置成"上升沿中断"
 * --------------------------------------------------------------------------
 * 芯片在 halt 状态下，只有外部中断能把 CPU 叫醒，
 * 所以这两个中断就是"门铃"，也是省电的前提。
 * ========================================================================== */
static void PD1_PD2_IR_Init(void) {
	// GPIO_Init(GPIOD, GPIO_Pin_1, GPIO_Mode_In_FL_IT); /* PD1：带中断的浮空输入 */
	GPIO_Init(GPIOD, GPIO_Pin_2, GPIO_Mode_In_FL_IT); /* PD2：带中断的浮空输入 */

	EXTI_DeInit();
	EXTI_SelectPort(EXTI_Port_D); /* 选 PD 这个端口 */
	// EXTI_SetPinSensitivity(EXTI_Pin_1, EXTI_Trigger_Rising);
	EXTI_SetPinSensitivity(EXTI_Pin_2, EXTI_Trigger_Rising);
}

/* ==========================================================================
 * 4. 低功耗设置
 * ========================================================================== */
static void power_init(void) {
	PWR_UltraLowPowerCmd(ENABLE); /* 休眠时关掉内部参考电压，更省电 */
	PWR_FastWakeUpCmd(ENABLE);	  /* 快速唤醒 */
}

/* ==========================================================================
 * 5. 时基读取
 * --------------------------------------------------------------------------
 * systick 是 uint16_t，在 8 位单片机上读 16 位变量可能"读到一半被打断"，
 * 所以先关中断、读走、再开中断，保证读到的是完整的一个值。
 * ========================================================================== */
uint16_t get_systick(void) {
#ifdef MOCK_PC
	/* 电脑模拟：没有 TIM4 中断，用标准库时钟换算成毫秒 */
	return (uint16_t)(clock() * 1000 / CLOCKS_PER_SEC);
#else
	uint16_t tick_tmp;
	_asm("sim"); /* 关中断 */
	tick_tmp = systick;
	_asm("rim"); /* 开中断 */
	return tick_tmp;
#endif
}

/**
 * @brief 阻塞延时（毫秒）
 *
 * 注意：这个函数是"死等"，会卡住整个主循环，所以只能用在
 *       初始化、电机动作这种"必须等它做完"的地方。
 *       业务逻辑里判断超时，一律用 get_systick() 做差，绝不用 delay。
 */
void delay(uint16_t ms) {
#ifdef MOCK_PC
	(void)ms; /* 电脑模拟：延时没意义，直接跳过，方便快速调试 */
#else
	uint16_t start = get_systick();
	while ((uint16_t)(get_systick() - start) < ms) {
		_asm("nop"); /* 空操作，防止极端优化把循环删掉 */
	}
#endif
}

/* ==========================================================================
 * 6. 进入深度休眠
 * --------------------------------------------------------------------------
 * 真正的省电就在这里：CPU 停止执行指令，只剩中断逻辑在待命，
 * 电流从毫安级降到微安级，干电池才能用一年。
 * ========================================================================== */
void System_EnterHalt(void) {

	/* ② 触摸芯片也进入低功耗扫描模式（不然它自己耗电也不少） */
	TSM12_EnterLowPower();
	/* ① 关掉暂时用不到的外设时钟 */
	CLK_PeripheralClockConfig(CLK_Peripheral_TIM4, DISABLE);
	CLK_PeripheralClockConfig(CLK_Peripheral_USART3, DISABLE);

	/* ③ 开总中断，保证外部中断能把自己叫醒 */
	enableInterrupts();

	/* ④ ★ CPU 停在这里，直到 PD1/PD2 来了上升沿 */
	_asm("halt");
}

/* ==========================================================================
 * 7. 唤醒恢复：把休眠时关掉的东西一件件打开
 * ========================================================================== */
void System_WakeupRestore(void) {
	CLK_init(); /* 重新配时钟（halt 醒来后 HSE 需要重新确认） */

	CLK_PeripheralClockConfig(CLK_Peripheral_TIM4, ENABLE);	  /* 定时器时钟 */
	CLK_PeripheralClockConfig(CLK_Peripheral_USART3, ENABLE); /* 串口时钟 */

	TIM4_ClearFlag(TIM4_FLAG_Update);
	TIM4_Cmd(ENABLE); /* 重新启动 1ms 时基 */

	TSM12_ExitLowPower(); /* 触摸芯片退出低功耗，恢复正常扫描 */

	/* 指纹模块的电源由状态机（lock_fsm.c）控制，这里不碰 */
}

/* ==========================================================================
 * 8. 系统总初始化
 * ========================================================================== */
void v_All_Init(void) {
	CLK_init();	 /* 时钟 16MHz */
	TIM4_init(); /* 1ms 时基 */

	PD1_PD2_IR_Init(); /* 两个唤醒源 */
	power_init();	   /* 低功耗选项 */

	// USART3_Init_57600(); /* 串口：接指纹模块，57600 波特率 */
	// vFinger_Init();		 /* 指纹模块电源脚初始化（默认断电） */
	v_Beep_Init();	/* 蜂鸣器 */
	v_Motor_Init(); /* 电机 */
	enableInterrupts();
	TSM12_Init(); /* 触摸芯片 */
}
