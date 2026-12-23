/**
 ******************************************************************************
 * @file    My_Beep.c
 * @brief   蜂鸣器：用"翻转引脚"的方式发声
 *
 * 【原理】
 *   这版硬件上没有专门的 PWM 驱动，蜂鸣器（或无源蜂鸣器+三极管）接在 PC7。
 *   在循环里不停地翻转 PC7，就产生方波；翻转得快，声音就高。
 *   循环次数越多，响的时间越长。
 *
 * 【要注意的地方】
 *   这些函数是"死等"式的阻塞函数（响的时候 CPU 什么都干不了）。
 *   因为每次只有几十毫秒，对本项目影响不大；
 *   真要做产品，建议改成定时器 PWM + 状态机计时，彻底不阻塞。
 ******************************************************************************
 */
#include "My_Beep.h"
#include "My_Other.h"
#include "stm8l15x.h"

/**
 * @brief 蜂鸣器引脚初始化（PC7 推挽输出）
 */
void v_Beep_Init(void) {
	GPIO_Init(GPIOC, GPIO_Pin_7, GPIO_Mode_Out_PP_High_Fast);
	GPIO_SetBits(GPIOC, GPIO_Pin_7); /* 默认不响 */
}

/**
 * @brief 短响一声："滴"（按键反馈）
 */
void v_Beep_Short(void) {
	uint16_t i = 0;
	for (i = 0; i < 30000; i++) {
		GPIO_ToggleBits(GPIOC, GPIO_Pin_7);
	}
	GPIO_SetBits(GPIOC, GPIO_Pin_7); /* 默认不响 */
}

/**
 * @brief 成功提示：连响两声"滴 滴"
 */
void v_Beep_Success(void) {
	v_Beep_Short();
	delay(80); /* 两声之间留个空隙，听起来才是"两下" */
	v_Beep_Short();
}

/**
 * @brief 错误提示：两声较长的"嘟—嘟—"
 */
void v_Beep_Error(void) {
	uint16_t i = 0;

	for (i = 0; i < 20000; i++) {
		GPIO_ToggleBits(GPIOC, GPIO_Pin_7);
	}
	GPIO_SetBits(GPIOC, GPIO_Pin_7); /* 默认不响 */
	delay(200);

	for (i = 0; i < 20000; i++) {
		GPIO_ToggleBits(GPIOC, GPIO_Pin_7);
	}
	GPIO_SetBits(GPIOC, GPIO_Pin_7); /* 默认不响 */
}
