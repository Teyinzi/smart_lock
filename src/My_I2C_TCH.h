#ifndef MY_I2C_TCH_H
#define MY_I2C_TCH_H

#include "stm8l15x.h"

#define key_password_num_x 1
#define key_password_num_0 6
#define key_password_num_1 4
#define key_password_num_2 5
#define key_password_num_3 9
#define key_password_num_4 3
#define key_password_num_5 8
#define key_password_num_6 10
#define key_password_num_7 2
#define key_password_num_8 7
#define key_password_num_9 11
#define key_password_num_y 12

uint8_t TSM12_Init(void);

void TSM12_EnterLowPower(void);

void TSM12_ExitLowPower(void);

uint8_t TSM12_ReadAllKeys(uint8_t *key_buf);

uint8_t TSM12_GetSingleKey(const uint8_t *key_buf);

uint8_t add_finger_process(void);

// void v_touch_module_infinite_loop_key_search(void);

#endif // MY_I2C_TCH_H
