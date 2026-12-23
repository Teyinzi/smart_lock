/**
 ******************************************************************************
 * @file    My_Motor.c
 * @brief   电机驱动实现
 *
 * 【硬件怎么接的】
 *   PF4 = IN1，PF5 = IN2，PF6 = nSLEEP（驱动芯片的"使能/睡眠"脚，高电平工作）
 *
 *   正转：IN1=1 IN2=0
 *   反转：IN1=0 IN2=1
 *   停止：IN1=0 IN2=0（两个都低，电机两端短接，会有一点刹车效果）
 *
 * 【为什么停止后要把 nSLEEP 拉低】
 *   驱动芯片待机时也在耗电（几毫安），拉低让它睡觉，电池才扛得住。
 *   所以每次动作前必须先把它叫醒（拉高），这点很容易漏，漏了就"按了没反应"。
 ******************************************************************************
 */
#include "My_Motor.h"
#include "My_Other.h"
#include "config.h"
#include "stm8l15x.h"

#define GPIO_Pin_In1    GPIO_Pin_4 /* PF4 -> IN1 */
#define GPIO_Pin_In2    GPIO_Pin_5 /* PF5 -> IN2 */
#define GPIO_Pin_Nsleep GPIO_Pin_6 /* PF6 -> nSLEEP */

/**
 * @brief 电机引脚初始化
 */
void v_Motor_Init(void)
{
    GPIO_Init(GPIOF, GPIO_Pin_In1, GPIO_Mode_Out_PP_High_Fast);
    GPIO_Init(GPIOF, GPIO_Pin_In2, GPIO_Mode_Out_PP_High_Fast);
    GPIO_Init(GPIOF, GPIO_Pin_Nsleep, GPIO_Mode_Out_PP_High_Fast);

    v_Motor_Stop(); /* 上电先确保电机不动、驱动芯片睡觉 */
}

/**
 * @brief 开始开锁：IN1 高、IN2 低
 *
 * 注意：这个函数"发完命令就返回"，电机不会自己停，
 *       必须由调用者过一会儿调用 v_Motor_Stop()。
 */
void v_Motor_Start_Unlock(void)
{
    GPIO_SetBits(GPIOF, GPIO_Pin_Nsleep); /* ① 先叫醒驱动芯片 */
    GPIO_SetBits(GPIOF, GPIO_Pin_In1);    /* ② IN1 高 */
    GPIO_ResetBits(GPIOF, GPIO_Pin_In2);  /* ③ IN2 低 -> 正转 */
}

/**
 * @brief 开始上锁：IN2 高、IN1 低
 */
void v_Motor_Start_Lock(void)
{
    GPIO_SetBits(GPIOF, GPIO_Pin_Nsleep);
    GPIO_ResetBits(GPIOF, GPIO_Pin_In1);
    GPIO_SetBits(GPIOF, GPIO_Pin_In2);
}

/**
 * @brief 停止电机并让驱动芯片睡觉
 */
void v_Motor_Stop(void)
{
    GPIO_ResetBits(GPIOF, GPIO_Pin_In1);
    GPIO_ResetBits(GPIOF, GPIO_Pin_In2);
    GPIO_ResetBits(GPIOF, GPIO_Pin_Nsleep);
}

/**
 * @brief 阻塞式开锁（转了 T_MOTOR_RUN 毫秒后自动停）
 */
void v_Motor_Unlock(void)
{
    v_Motor_Start_Unlock();
    delay(T_MOTOR_RUN);
    v_Motor_Stop();
}

/**
 * @brief 阻塞式上锁
 */
void v_Motor_lock(void)
{
    v_Motor_Start_Lock();
    delay(T_MOTOR_RUN);
    v_Motor_Stop();
}
