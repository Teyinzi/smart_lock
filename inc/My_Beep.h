/**
 ******************************************************************************
 * @file    My_Beep.h
 * @brief   蜂鸣器提示音
 *
 * 三种声音，用户靠"听"就知道发生了什么（没有屏幕的锁全靠它）：
 *   v_Beep_Short()   "滴"        —— 按键有效 / 操作进行中
 *   v_Beep_Success() "滴滴"      —— 操作成功（开锁 / 录入完成）
 *   v_Beep_Error()   "嘟—嘟—"    —— 操作失败（密码错 / 指纹不匹配）
 ******************************************************************************
 */
#ifndef MY_BEEP_H
#define MY_BEEP_H

#include "stm8l15x.h"

void v_Beep_Init(void);
void v_Beep_Short(void);   /* 短响一声 */
void v_Beep_Success(void); /* 连响两声：成功 */
void v_Beep_Error(void);   /* 两声长音：失败 */

#endif /* MY_BEEP_H */
