/**
 ******************************************************************************
 * @file    My_Motor.h
 * @brief   电机驱动（H 桥 + nSLEEP 使能）
 *
 * 【两种用法，别混用】
 *   1. 非阻塞用法（状态机用这个）：Start_XXX 开始转 -> 状态机自己计时 -> Stop 停
 *      好处：电机转的那 800ms 里，主循环照样能扫按键、收串口。
 *   2. 阻塞用法（老代码 / 简单测试用这个）：v_Motor_Unlock() 里自带延时，
 *      函数返回时动作已经做完了（代价是这段时间 CPU 干不了别的）。
 ******************************************************************************
 */
#ifndef MY_MOTOR_H
#define MY_MOTOR_H

void v_Motor_Init(void);

/* ---- 非阻塞三件套（推荐） ---- */
void v_Motor_Start_Unlock(void); /* 开始开锁（电机正转） */
void v_Motor_Start_Lock(void);   /* 开始上锁（电机反转） */
void v_Motor_Stop(void);         /* 立刻停转 + 驱动芯片进入睡眠 */

/* ---- 阻塞封装（内部就是上面三件套 + 延时） ---- */
void v_Motor_Unlock(void);
void v_Motor_lock(void);

#endif /* MY_MOTOR_H */
