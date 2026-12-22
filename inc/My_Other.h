#ifndef MY_OTHER_H
#define MY_OTHER_H
#include "stm8l15x.h"
extern volatile uint16_t systick;
extern volatile uint8_t g_touch_wake_flag;
extern volatile uint8_t g_finger_started;
void delay(uint16_t ms);
void v_All_Init(void);
void v_Main_StateMachine(void);
uint16_t get_systick(void);

#endif // MY_OTHER_H