#include "My_Motor.h"
#include "My_Other.h"
#include "stm8l15x.h"

#define GPIO_Pin_In1 GPIO_Pin_4
#define GPIO_Pin_In2 GPIO_Pin_5
#define GPIO_Pin_Nsleep GPIO_Pin_6

void v_Motor_Init(void) // 实现初始化电机引脚,关闭cv520的电源
{

  GPIO_Init(GPIOF, GPIO_Pin_In1, GPIO_Mode_Out_PP_High_Fast);
  GPIO_Init(GPIOF, GPIO_Pin_In2, GPIO_Mode_Out_PP_High_Fast);
  GPIO_Init(GPIOF, GPIO_Pin_Nsleep, GPIO_Mode_Out_PP_High_Fast); // 高电平工作
}
/**
 * @brief 解锁
 *
 * @param
 */
void v_Motor_Unlock(void) {

  GPIO_SetBits(GPIOF, GPIO_Pin_In1);
  GPIO_ResetBits(GPIOF, GPIO_Pin_In2);
  delay(1000);
  GPIO_ResetBits(GPIOF, GPIO_Pin_In1);
  GPIO_ResetBits(GPIOF, GPIO_Pin_Nsleep); // 睡眠
}

/**
 * @brief 锁
 *
 * @param
 */
void v_Motor_lock(void){

  GPIO_SetBits(GPIOF, GPIO_Pin_In2);
  GPIO_ResetBits(GPIOF, GPIO_Pin_In1);
  delay(1000);
  GPIO_ResetBits(GPIOF, GPIO_Pin_In2);
  GPIO_ResetBits(GPIOF, GPIO_Pin_Nsleep);
}
