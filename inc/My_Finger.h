/**
 ******************************************************************************
 * @file    My_Finger.h
 * @brief   指纹模块【驱动层】：电源控制 + 串口收发 + 协议帧解析
 *
 * 【这一层只管"通信"，不管"业务"】
 *   它只有三件本事：
 *     1. 上电/断电（PB1 控制 PNP 三极管）
 *     2. 把字节塞进环形缓冲（中断里做）、从里面取出来（主循环里做）
 *     3. 把一串字节"拼"成一帧完整的数据包，并判断校验和对不对
 *
 *   "录指纹要按几次手""比对成功后开不开锁"这些，属于业务，
 *   在 fingerprint.c（任务机）和 lock_fsm.c（状态机）里，不在这里。
 ******************************************************************************
 */
#ifndef MY_FINGER_H
#define MY_FINGER_H

#include "stm8l15x.h"

#define RING_BUF_SIZE 128 /* 串口环形缓冲区大小（字节） */
#define PACK_BUF_SIZE 128 /* 解析一帧用的缓冲区大小 */

/* ---------------- 常用命令表（都是提前算好校验和的常量数组） ---------------- */
extern const uint8_t Cmd_Try_0[];             /* 0x35 握手：告诉模块主机在 */
extern const uint8_t Cmd_Photo_1[];           /* 0x01 采图：让模块拍一张指纹图 */
extern const uint8_t Cmd_Feature_Build_2[];   /* 0x02 生成特征 -> 存 1 号缓冲区 */
extern const uint8_t Cmd_Feature_Build_2_2[]; /* 0x02 生成特征 -> 存 2 号缓冲区 */
extern const uint8_t Cmd_Feature_Add[];       /* 0x05 合并 1、2 号缓冲区成模板 */
extern const uint8_t Cmd_Feature_Check[];     /* 0x04 在指纹库里搜索比对 */
extern const uint8_t Cmd_Delate_ALL[];        /* 0x0D 清空全部指纹 */
extern const uint8_t Cmd_Close[];             /* 0x33 让模块自己休眠 */

/* 每条命令的字节长度（C 语言里 extern 数组拿不到 sizeof，所以这里写死并注释清楚） */
#define CMD_LEN_TRY     12 /* EF 01 FF FF FF FF 01 00 03 35 00 39 */
#define CMD_LEN_PHOTO   12 /* EF 01 FF FF FF FF 01 00 03 01 00 05 */
#define CMD_LEN_BUILD1  13 /* EF 01 FF FF FF FF 01 00 04 02 01 00 08 */
#define CMD_LEN_BUILD2  13 /* EF 01 FF FF FF FF 01 00 04 02 02 00 09 */
#define CMD_LEN_ADD     12 /* EF 01 FF FF FF FF 01 00 03 05 00 09 */
#define CMD_LEN_CHECK   17 /* EF 01 FF FF FF FF 01 00 08 04 01 00 00 00 64 00 72 */
#define CMD_LEN_DELALL  12 /* EF 01 FF FF FF FF 01 00 03 0D 00 11 */
#define CMD_LEN_CLOSE   12 /* EF 01 FF FF FF FF 01 00 03 33 00 37 */

/* ---------------- 电源与初始化 ---------------- */
void vFinger_Init(void);   /* 初始化电源脚，默认断电 */
void Finger_PowerOn(void); /* 上电（内含 100ms 等待模块启动） */
void Finger_PowerOff(void);/* 断电（最省电的状态） */

/* ---------------- 接收缓冲 ---------------- */
void v_Push_Buf_Ring(uint8_t Byte); /* 串口中断里调用：存一个字节 */
void vFinger_Clear_Rx(void);        /* 主循环里调用：把缓冲区清空 */
void vFinger_Parse_Reset(void);     /* 把帧解析器复位到"等包头"状态 */

/* ---------------- 解析结果 ---------------- */
/**
 * @brief 把缓冲区里所有字节都喂给解析器，然后看有没有攒出一整帧
 * @return -1 = 还没收到完整的一帧；其它 = 模块的确认码（0x00 表示指令执行成功）
 *
 * 这个函数是"新架构"的核心：业务层每次调用它，就知道模块回话了没有、
 * 回的是"成功"还是"某种错误"。
 */
int16_t uFinger_Poll_Frame(void);

uint16_t uFinger_Get_Last_Id(void); /* 上一帧里带的指纹编号（比对成功时就是它） */

#endif /* MY_FINGER_H */
