/*=====================================================================
 * mock_spl.c  ——  PC 模拟构建专用的 STM8 标准外设库(SPL)桩函数
 *---------------------------------------------------------------------
 * 作用：
 *   在电脑上编译/调试本项目时，把那些会读写 STM8 真实硬件寄存器的
 *   库函数替换成"假动作"，让程序能在 Windows 上跑起来，
 *   从而可以单步调试你自己的业务逻辑（状态机、指纹协议等）。
 *
 * 重要说明：
 *   1. 这些函数在电脑上【什么都不做】，也不会真正操作硬件；
 *   2. 本文件【只】用于 PC 模拟，绝不参与 STM8 真机固件编译；
 *   3. 返回值不是随便填的，见下面带 ★ 的两处，填错会导致程序卡死。
 *===================================================================*/

#include <stdint.h>
#include <stdio.h>   /* 用 printf 把串口数据打到电脑控制台 */

/*---------------------------------------------------------------------
 * ★ 这两个函数必须返回 1（SET），不能返回 0
 *   原因：源码里有等待循环
 *     My_Usart.c:20  while (USART_GetFlagStatus(..., USART_FLAG_TXE) == RESET);
 *     My_Other.c:16  while (CLK_GetFlagStatus(CLK_FLAG_HSERDY) == RESET);
 *   只要返回 0，这两个 while 就永远出不来，程序直接卡死。
 *   SPL 里 RESET = 0，SET = !RESET = 1。
 *-------------------------------------------------------------------*/
int CLK_GetFlagStatus(void)   { return 1; }   /* ★ 假装时钟已就绪 */
int USART_GetFlagStatus(void) { return 1; }   /* ★ 假装串口可发送 */

/*---------------------------------------------------------------------
 * 以下函数被业务代码调用，但不影响流程判断，一律返回 0 / 什么都不做
 *-------------------------------------------------------------------*/

/* ---- 时钟 CLK ---- */
int CLK_HSEConfig(void)                { return 0; }
int CLK_PeripheralClockConfig(void)    { return 0; }
int CLK_SYSCLKDivConfig(void)          { return 0; }
int CLK_SYSCLKSourceConfig(void)       { return 0; }

/* ---- 外部中断 EXTI ---- */
int EXTI_DeInit(void)                  { return 0; }
int EXTI_SelectPort(void)              { return 0; }
int EXTI_SetPinSensitivity(void)       { return 0; }

/* ---- 通用输入输出 GPIO ---- */
int GPIO_Init(void)                    { return 0; }
int GPIO_SetBits(void)                 { return 0; }
int GPIO_ResetBits(void)               { return 0; }
int GPIO_ToggleBits(void)              { return 0; }

/* 读引脚电平：返回 0 表示"低电平"。
 * 如果你要模拟按键按下/传感器触发，可以在这里改成返回 1。
 * 例如：改成 { return 1; } 之后，所有读引脚的地方都当成高电平。 */
int GPIO_ReadInputDataBit(void)        { return 0; }

/* ---- 中断控制器 ITC ---- */
int ITC_SetSoftwarePriority(void)      { return 0; }

/* ---- 低功耗 PWR ---- */
int PWR_FastWakeUpCmd(void)            { return 0; }
int PWR_UltraLowPowerCmd(void)         { return 0; }

/* ---- 定时器 TIM4 ---- */
int TIM4_ClearFlag(void)               { return 0; }
int TIM4_Cmd(void)                     { return 0; }
int TIM4_DeInit(void)                  { return 0; }
int TIM4_ITConfig(void)                { return 0; }
int TIM4_TimeBaseInit(void)            { return 0; }

/* ---- 串口 USART ---- */
int USART_Cmd(void)                    { return 0; }
int USART_Init(void)                   { return 0; }
int USART_ITConfig(void)               { return 0; }

/* 串口发一个字节：这里直接打到电脑的控制台。
 * 这样你的调试打印、发给指纹模块的命令，都能在终端里看见。
 * 第一个参数是串口指针(用不上)，第二个是要发的字节。 */
int USART_SendData8(void *USARTx, uint8_t data)
{
	(void)USARTx;
	putchar(data);      /* 把字节当字符输出 */
	fflush(stdout);     /* 立刻刷新，避免输出被缓冲看不到 */
	return 0;
}
