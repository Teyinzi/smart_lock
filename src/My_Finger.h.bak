#ifndef MY_FINGER_H
#define MY_FINGER_H

#define RING_BUF_SIZE 128 // 环形接收缓冲区大小
#define PACK_BUF_SIZE 128 // 单包最大缓存，收模板包建议改256+

#include "stm8l15x.h"

void vFinger_Init(void);
void Finger_PowerOff(void);
void Finger_PowerOn(void);
void v_Push_Buf_Ring(uint8_t Byte);

void vFinger_Run_Reset(void);

int8_t vFinger_Run_NonBlock(void);

uint8_t vFinger_Delate_All(void);

uint8_t vFinger_ADD(uint8_t i);

uint8_t add_finger_process(uint8_t i);

#endif // MY_FINGER_H