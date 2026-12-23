/**
 ******************************************************************************
 * @file    password.h
 * @brief   密码模块：把密码存进 EEPROM（断电不丢），并提供校验接口
 *
 * 生活化理解：
 *   密码不能只放在 RAM 里——一断电就没了，用户每次开机都要重设密码。
 *   所以要把密码写进 EEPROM（相当于"不要电也不会忘事的便签本"）。
 *
 *   这个模块干三件事：
 *     1. 开机时把密码从 EEPROM 读出来（没写过就写一套出厂默认密码）
 *     2. 校验：判断用户输的密码对不对
 *     3. 修改：把新密码写回 EEPROM
 ******************************************************************************
 */
#ifndef PASSWORD_H
#define PASSWORD_H

#include "stm8l15x.h"

void Pwd_Load(void);                                    /* 开机调用：读密码 / 首次写入默认值 */

uint8_t Pwd_Check_User(const uint8_t *pwd, uint8_t len); /* 校验用户密码：1=对，0=错 */
uint8_t Pwd_Check_Admin(const uint8_t *pwd, uint8_t len);/* 校验管理员密码 */

void Pwd_Save_User(const uint8_t *pwd);                  /* 保存新的用户密码 */
void Pwd_Get_User(uint8_t *out);                         /* 取出当前用户密码（调试/显示用） */

#endif /* PASSWORD_H */
