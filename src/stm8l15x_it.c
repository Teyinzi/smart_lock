/**
 ******************************************************************************
 * @file    stm8l15x_it.c
 * @brief   【前台】所有中断服务函数
 *
 * 中断里只干两件事：
 *   ① 清中断标志（不清会一直重复进中断，程序像卡死一样）
 *   ② 把数据/状态存起来（毫秒数 +1、串口字节进缓冲、置唤醒标记）
 *
 * ★ 绝对不要在中断里做：延时、等串口、驱动电机、算指纹。
 *   中断执行时其它中断全被挡住，重活要留给主循环。
 *
 * 本文件真正干活的只有 4 个：
 *   TIM4 更新中断（第25号）  -> systick++         系统心跳
 *   USART3 接收中断（第22号）-> 收字节进环形缓冲   指纹模块回话
 *   EXTI1（PD1，第9号）      -> g_finger_wake = 1  手指摸了指纹头
 *   EXTI2（PD2，第10号）     -> g_touch_wake_flag = 1  手指摸了按键
 * 其余都是占位空函数（向量表要求每个入口都有，否则链接报错）
 ******************************************************************************
 */
#include "stm8l15x.h"
#include "stm8l15x_exti.h"
#include "My_Finger.h"
#include "My_Other.h"

/* ==========================================================================
 * 一、异常类中断
 * ========================================================================== */

/* TRAP：非法指令等严重错误 */
INTERRUPT_HANDLER_TRAP(TRAP_IRQHandler)
{
}

INTERRUPT_HANDLER(FLASH_IRQHandler, 1) {}
INTERRUPT_HANDLER(DMA1_CHANNEL0_1_IRQHandler, 2) {}
INTERRUPT_HANDLER(DMA1_CHANNEL2_3_IRQHandler, 3) {}
INTERRUPT_HANDLER(RTC_CSSLSE_IRQHandler, 4) {}
INTERRUPT_HANDLER(EXTIE_F_PVD_IRQHandler, 5) {}
INTERRUPT_HANDLER(EXTIB_G_IRQHandler, 6) {}
INTERRUPT_HANDLER(EXTID_H_IRQHandler, 7) {}
INTERRUPT_HANDLER(EXTI0_IRQHandler, 8) {}

/* ==========================================================================
 * 二、EXTI1（PD1）：指纹头被手指摸到 —— 负责把睡着的 MCU 叫醒
 * ========================================================================== */
INTERRUPT_HANDLER(EXTI1_IRQHandler, 9)
{
    if (EXTI_GetITStatus(EXTI_IT_Pin1) != RESET) {
        EXTI_ClearITPendingBit(EXTI_IT_Pin1); /* 清标志 */
        g_finger_wake = 1;                    /* 记下"是摸指纹叫醒的" */
    }
}

/* ==========================================================================
 * 三、EXTI2（PD2）：触摸按键被摸到 —— 同上，只负责叫醒
 * ========================================================================== */
INTERRUPT_HANDLER(EXTI2_IRQHandler, 10)
{
    if (EXTI_GetITStatus(EXTI_IT_Pin2) != RESET) {
        EXTI_ClearITPendingBit(EXTI_IT_Pin2);
        g_touch_wake_flag = 1;
    }
}

INTERRUPT_HANDLER(EXTI3_IRQHandler, 11) {}
INTERRUPT_HANDLER(EXTI4_IRQHandler, 12) {}
INTERRUPT_HANDLER(EXTI5_IRQHandler, 13) {}
INTERRUPT_HANDLER(EXTI6_IRQHandler, 14) {}
INTERRUPT_HANDLER(EXTI7_IRQHandler, 15) {}
INTERRUPT_HANDLER(LCD_AES_IRQHandler, 16) {}
INTERRUPT_HANDLER(SWITCH_CSS_BREAK_DAC_IRQHandler, 17) {}
INTERRUPT_HANDLER(ADC1_COMP_IRQHandler, 18) {}
INTERRUPT_HANDLER(TIM2_UPD_OVF_TRG_BRK_USART2_TX_IRQHandler, 19) {}
INTERRUPT_HANDLER(TIM2_CC_USART2_RX_IRQHandler, 20) {}
INTERRUPT_HANDLER(TIM3_UPD_OVF_TRG_BRK_USART3_TX_IRQHandler, 21) {}

/* ==========================================================================
 * 四、USART3 接收中断（接指纹模块）：收一个字节，塞进环形缓冲
 * --------------------------------------------------------------------------
 * 串口数据来得快，主循环可能正忙。中断先接住，主循环有空再解析，一个都不丢。
 * IDLE 标志（一串数据发完）也要处理，否则会一直进中断。
 * ========================================================================== */
INTERRUPT_HANDLER(TIM3_CC_USART3_RX_IRQHandler, 22)
{
    if (USART_GetITStatus(USART3, USART_IT_RXNE) == SET) {
        uint8_t rx_Byte = USART_ReceiveData8(USART3);
        v_Push_Buf_Ring(rx_Byte); /* 塞进环形缓冲 */
        USART_ClearITPendingBit(USART3, USART_IT_RXNE);
    }
    if (USART_GetITStatus(USART3, USART_IT_IDLE) == SET) {
        (void)USART3->SR;                 /* 硬件规定的清零顺序：先读状态寄存器 */
        (void)USART_ReceiveData8(USART3); /* 再读数据寄存器 */
    }
}

INTERRUPT_HANDLER(TIM1_UPD_OVF_TRG_COM_IRQHandler, 23) {}
INTERRUPT_HANDLER(TIM1_CC_IRQHandler, 24) {}

/* ==========================================================================
 * 五、TIM4 更新中断：系统心跳，每 1ms 跳一次
 * --------------------------------------------------------------------------
 * 全部代码里"过了多少毫秒"都靠 systick 这个数字：
 *   锁自己算超时、电机计时、delay() 都读它。
 * ========================================================================== */
INTERRUPT_HANDLER(TIM4_UPD_OVF_TRG_IRQHandler, 25)
{
    if (TIM4_GetITStatus(TIM4_IT_Update) == SET) {
        TIM4_ClearITPendingBit(TIM4_IT_Update);
        systick++; /* 毫秒数 +1 */
    }
}

INTERRUPT_HANDLER(SPI1_IRQHandler, 26) {}
INTERRUPT_HANDLER(USART1_TX_TIM5_UPD_OVF_TRG_BRK_IRQHandler, 27) {}
INTERRUPT_HANDLER(USART1_RX_TIM5_CC_IRQHandler, 28) {}
INTERRUPT_HANDLER(I2C1_SPI2_IRQHandler, 29) {}
