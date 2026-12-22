#include "My_Other.h"
#include "My_Beep.h"
#include "My_Finger.h"
#include "My_I2C_TCH.h"
#include "My_Motor.h"
#include "My_Usart.h"
#include "main.h"
#include "stm8l15x.h"
#include "stm8l15x_exti.h"
#include "stm8l15x_tim4.h"
#include <string.h>

/* MOCK_PC：只有在电脑上模拟编译时才定义这个宏（见 CMakeLists.txt）。
   真机用 Cosmic 编译时宏不存在，下面这段代码完全不参与，不影响固件。 */
#ifdef MOCK_PC
#include <time.h> /* 用标准库 clock() 代替硬件定时器 */
#endif

volatile uint16_t systick = 0;
static void CLK_init(void) {
	CLK_HSEConfig(CLK_HSE_ON);
	while (CLK_GetFlagStatus(CLK_FLAG_HSERDY) == RESET)
		;
	CLK_SYSCLKSourceConfig(CLK_SYSCLKSource_HSE);
	CLK_SYSCLKDivConfig(CLK_SYSCLKDiv_1);
}

static void TIM4_init(void) {
	// 1. 打开TIM4外设时钟
	CLK_PeripheralClockConfig(CLK_Peripheral_TIM4, ENABLE);
	// 2. 复位TIM4
	TIM4_DeInit();
	// 3. 时基初始化：5us中断
	TIM4_TimeBaseInit(TIM4_Prescaler_32, 249);
	// 5. 开启更新中断（溢出中断）
	TIM4_ITConfig(TIM4_IT_Update, ENABLE);
	ITC_SetSoftwarePriority(TIM4_UPD_OVF_TRG_IRQn, ITC_PriorityLevel_1);
	// 6. 清除更新标志，防止一打开就进中断
	TIM4_ClearFlag(TIM4_FLAG_Update);
	// 7. 使能TIM4
	TIM4_Cmd(ENABLE);
}

/**
 * @brief Construct a new pd1 wakeup init object
 *
 */
static void PD1_PD2_IR_Init(void) {
	// 1. PD1 配置为【带中断的浮空输入】
	GPIO_Init(GPIOD, GPIO_Pin_1, GPIO_Mode_In_FL_IT);
	GPIO_Init(GPIOD, GPIO_Pin_2, GPIO_Mode_In_FL_IT);

	// 2. EXTI 复位
	EXTI_DeInit();

	// 3. 选择 PD 这个端口给 EXTI_Pin_1（选端口：PD）
	EXTI_SelectPort(EXTI_Port_D);

	// 4. 设置 EXTI_Pin_1 为【高电平触发】（高电平唤醒）
	EXTI_SetPinSensitivity(EXTI_Pin_1, EXTI_Trigger_Rising);
	EXTI_SetPinSensitivity(EXTI_Pin_2, EXTI_Trigger_Rising);
}

/**
 * @brief Construct a new power object
 *
 */
static void power(void) {
	PWR_UltraLowPowerCmd(ENABLE); // 开启：休眠时可以关掉内部参考电压，省电流；代价是唤醒时要等参考电压稳定，唤醒时间更长。
	PWR_FastWakeUpCmd(ENABLE);	  // 快速唤醒
}

/**
 * @brief Get the systick object
 *
 * @return uint32_t
 */
uint16_t get_systick(void) {
#ifdef MOCK_PC
	/* PC 模拟：没有 TIM4 中断去累加 systick，改用系统时钟换算毫秒。
	   这样 delay() 的 while 循环才能正常结束，不会卡死。 */
	return (uint16_t)(clock() * 1000 / CLOCKS_PER_SEC);
#else
	uint16_t tick_tmp;
	_asm("sim");
	tick_tmp = systick;
	_asm("rim");
	return tick_tmp;
#endif
}

/**
 * @brief
 *
 * @param
 */
void delay(uint16_t ms) {
#ifdef MOCK_PC
	/* PC 模拟：没有真实硬件，延时毫无意义，直接跳过。
	   好处是程序跑得快，方便单步调试业务逻辑。 */
	(void)ms;
#else
	uint16_t start = get_systick();
	while (get_systick() - start < ms) {
		_asm("nop"); // 留空操作，避免极端优化删空循环
	}
#endif
}
/**
 * @brief 进入深度休眠函数
 *
 */
void System_EnterHalt(void) {
	// 1. 关闭不必要的外设时钟，进一步省电
	CLK_PeripheralClockConfig(CLK_Peripheral_TIM4, DISABLE);
	CLK_PeripheralClockConfig(CLK_Peripheral_USART3, DISABLE);

	// 2. 配置触摸进入低功耗扫描
	TSM12_EnterLowPower();

	// 3. 清除触摸唤醒标志，等待中断触发
	g_touch_wake_flag = 0;

	// 4. 开启总中断，确保EXTI能唤醒
	enableInterrupts();

	// 5. 进入Halt深度休眠模式，直到EXTI中断唤醒
	_asm("halt");
}

/**
 * @brief 系统唤醒恢复函数
 *
 */
void System_WakeupRestore(void) {
	// 1. 恢复系统时钟,配置为HSE
	CLK_init();
	CLK_PeripheralClockConfig(CLK_Peripheral_TIM4, ENABLE);
	CLK_PeripheralClockConfig(CLK_Peripheral_USART3, ENABLE);

	// 2. 触摸退出低功耗，恢复正常扫描
	TSM12_ExitLowPower();

	// 3. 指纹模块上电，准备识别
	Finger_PowerOn();

	// 4. 清唤醒标志
	g_touch_wake_flag = 0;
}

/**
 * @brief
 *
 */
void v_All_Init(void) {
	CLK_init();
	TIM4_init();
	PD1_PD2_IR_Init();
	enableInterrupts();
	USART3_Init_57600();
	vFinger_Init();
	v_Beep_Init();
	v_Motor_Init();
	TSM12_Init();
}

// ========================================= 主函数
// =========================================

// 系统状态枚举
typedef enum {
	SYS_SLEEP,			// 深度休眠：MCU Halt + 触摸低功耗扫描 + 指纹断电
	SYS_WAKE_READY,		// 唤醒就绪：刚退出休眠，恢复时钟和外设
	SYS_DETECT_WAIT,	// 检测等待：同时扫描触摸按键 + 指纹识别，超时自动休眠
	SYS_PASSWORD_INPUT, // 密码输入中：连续按键输入
	SYS_FINGER_ENROLL,	// 指纹录入中：输入ID后执行录入流程
	SYS_UNLOCKING,		// 解锁执行：电机转动开锁
	SYS_ERROR_TIP		// 错误提示：蜂鸣器报错
} Sys_State_t;

// 全局系统状态（主循环和中断都只读写标志，不直接改状态）
volatile Sys_State_t g_sys_state = SYS_SLEEP;
volatile uint8_t g_touch_wake_flag = 0; // 触摸唤醒标志（中断置1，主循环清0）
volatile uint8_t g_finger_started = 0;	// 0=未启动指纹，1=已启动指纹

void v_Main_StateMachine(void) {
	uint8_t ret = 1;
	uint8_t key_data[3];
	uint8_t pressed_key = 0;
	static uint16_t timeout_start = 0;

	// 按键输入相关变量
	static uint8_t key_buf[10];
	static uint8_t key_idx = 0;
	static uint8_t wait_release = 1;

	// 密码定义（和你原来的一致）
	const uint8_t key_password[6] = {key_password_num_0, key_password_num_8, key_password_num_0, key_password_num_5, key_password_num_0, key_password_num_1};

	switch (g_sys_state) {
	// ==================== 状态1：深度休眠 ====================
	case SYS_SLEEP:
		System_EnterHalt(); // 进去就停在这里，直到被触摸中断唤醒
		// 唤醒后自动跳到下一个状态
		g_sys_state = SYS_WAKE_READY;
		break;

	// ==================== 状态2：唤醒就绪 ====================
	case SYS_WAKE_READY:
		System_WakeupRestore(); // 恢复外设、指纹上电
		key_idx = 0;			// 清空按键缓存
		wait_release = 1;
		g_finger_started = 0; // 初始：未启动指纹
		g_sys_state = SYS_DETECT_WAIT;
		break;

	// ==================== 状态3：检测等待（同时扫触摸+指纹）
	// ====================
	case SYS_DETECT_WAIT:
		// 3.1 先检测触摸按键
		ret = TSM12_ReadAllKeys(key_data);
		if (ret == 0) {
			pressed_key = TSM12_GetSingleKey(key_data);

			if (pressed_key == 0) {
				// 无按键，标记已松手
				wait_release = 1;
				vFinger_Run_Reset(); // 复位指纹状态机
									 // g_finger_started = 1;		   // 标记已启动
									 // timeout_start = get_systick(); // 从松手开始算总超时
			} else if (pressed_key == 0xFF) {
				if (wait_release) //     返回多键
				{
					v_Beep_Error();
					wait_release = 0;
				}
			} else {
				// 有效单键按下，进入密码输入状态
				if (wait_release) {
					// key_buf[key_idx] = pressed_key;
					// key_idx++;
					v_Beep_Short();
					wait_release = 0;
					timeout_start = get_systick(); // 重置超时
					g_finger_started = 0;		   // 进入密码输入，暂停指纹检测
					switch (pressed_key) {
					case key_password_num_x: {
						g_sys_state = SYS_DETECT_WAIT;
					} break;
					default: {
						g_sys_state = SYS_PASSWORD_INPUT;
						key_idx = 0; // 清空按键缓存
					} break;
					}
				}
			}
		}
		// 3.2 只有启动标志置1后，才检测指纹
		if (g_finger_started == 1) {
			int8_t res = vFinger_Run_NonBlock();
			if (res == 1) {
				// 指纹识别成功，直接解锁
				g_sys_state = SYS_UNLOCKING;
				g_finger_started = 0;
			}
		}

		// 3.3 总超时判断：从松手开始算，5秒没操作就休眠
		if (get_systick() - timeout_start > 5000) {
			Finger_PowerOff();	  // 指纹断电
			g_finger_started = 0; // 清除标志
			g_sys_state = SYS_SLEEP;
		}
		break;

	// ==================== 状态4：密码输入中 ====================
	case SYS_PASSWORD_INPUT:
		ret = TSM12_ReadAllKeys(key_data);
		if (ret == 0) {
			pressed_key = TSM12_GetSingleKey(key_data);

			if (pressed_key == 0) {
				wait_release = 1;
			} else if (pressed_key == 0xFF) {
				if (wait_release) {
					v_Beep_Error();
					wait_release = 0;
				}
			} else {
				if (wait_release) {
					key_buf[key_idx] = pressed_key;
					key_idx++;
					v_Beep_Short();
					wait_release = 0;
					timeout_start = get_systick(); // 重置超时
					// 输满7位，校验密码加命令位
					if (key_idx == 6) {
						if (memcmp(key_password, key_buf, 6) == 0) {
							// 密码正确，判断命令位
							if (key_buf[6] == key_password_num_y) { // 第7个有效按键
								// 命令：解锁
								g_sys_state = SYS_UNLOCKING;
							} else if (key_buf[6] == key_password_num_x) {
								// 命令：进入指纹录入
								g_sys_state = SYS_FINGER_ENROLL;
								key_idx = 0; // 重置缓存下标
							}
						} else {
							// 密码错误
							v_Beep_Error();
							key_idx = 0;
							timeout_start = get_systick();
						}
					}
				}
			}
		}

		// 密码输入超时：10秒没输完，清空并回到检测等待
		if (get_systick() - timeout_start > 10000) {
			key_idx = 0;
			g_sys_state = SYS_DETECT_WAIT; //
			timeout_start = get_systick();
		}
		break;

	// ==================== 状态5：指纹录入中 ====================
	case SYS_FINGER_ENROLL:
		// 调用你原来的录入子流程，阻塞式执行，完成后自动返回
		if (g_finger_started == 1) {
			if (add_finger_process() == 1) {
				// 录入完成后，回到检测等待
				g_sys_state = SYS_DETECT_WAIT;
				g_finger_started = 0;
			}
		}

		timeout_start = get_systick();
		key_idx = 0;
		break;

	// ==================== 状态6：解锁执行 ====================
	case SYS_UNLOCKING:
		v_Motor_Unlock();
		delay(10000); // 保持开锁10秒
		v_Motor_lock();
		// 解锁完成，回到检测等待，重置超时
		g_sys_state = SYS_DETECT_WAIT;
		timeout_start = get_systick();
		key_idx = 0;
		break;

	// ==================== 状态7：错误提示 ====================
	case SYS_ERROR_TIP:
		v_Beep_Error();
		g_sys_state = SYS_DETECT_WAIT;
		timeout_start = get_systick();
		break;

	default:
		g_sys_state = SYS_SLEEP;
		break;
	}
}
