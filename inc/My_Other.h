/**
 ******************************************************************************
 * @file    My_Other.h
 * @brief   系统级公共函数：初始化、时基、休眠与唤醒
 *
 * 这个文件是"底层系统层"，不放任何锁的业务逻辑。
 * 业务逻辑请去 lock_fsm.c。
 ******************************************************************************
 */
#ifndef MY_OTHER_H
#define MY_OTHER_H

/* 不写 <stdint.h>：标准库的 uint8_t 和芯片库 stm8l15x.h 里的 typedef
   在电脑模拟编译时会打架（一个说 int，一个说 long）。
   统一用芯片库的类型定义，两边都干净。 */
#include "stm8l15x.h"

/* 全局毫秒计数器：由 TIM4 的 1ms 中断不断 +1，数到 65535 后回绕到 0 */
extern volatile uint16_t systick;

/* 唤醒标志：中断里置 1，状态机读走后清 0 */
extern volatile uint8_t g_touch_wake_flag; /* 触摸按键把系统叫醒的 */
extern volatile uint8_t g_finger_wake;     /* 手指摸到指纹头把系统叫醒的 */

void delay(uint16_t ms);          /* 阻塞式毫秒延时（只在初始化和电机动作里用） */
uint16_t get_systick(void);       /* 读当前毫秒数（安全读法，防止被打断读歪） */
void v_All_Init(void);            /* 整个硬件系统的初始化 */
void System_EnterHalt(void);      /* 进入深度休眠（一直停在这里，直到被中断叫醒） */
void System_WakeupRestore(void);  /* 从休眠唤醒后，把外设一个个恢复回来 */

#endif /* MY_OTHER_H */
