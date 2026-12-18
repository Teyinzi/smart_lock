/* STM8L05x 完整中断向量表
 * 物理下标 = (向量地址 - 0x8000) / 4
 * 所有函数名与 stm8l15x_it.h 声明完全一致
 */
typedef void @far (*interrupt_handler_t)(void);

struct interrupt_vector {
	unsigned char interrupt_instruction;
	interrupt_handler_t interrupt_handler;
};

/************************
 * 所有中断函数外部声明
 * 与 stm8l15x_it.h 一一对应
 ************************/
extern @far @interrupt void TRAP_IRQHandler(void);
extern @far @interrupt void FLASH_IRQHandler(void);
extern @far @interrupt void DMA1_CHANNEL0_1_IRQHandler(void);
extern @far @interrupt void DMA1_CHANNEL2_3_IRQHandler(void);
extern @far @interrupt void RTC_CSSLSE_IRQHandler(void);
extern @far @interrupt void EXTIE_F_PVD_IRQHandler(void);
extern @far @interrupt void EXTIB_G_IRQHandler(void);
extern @far @interrupt void EXTID_H_IRQHandler(void);
extern @far @interrupt void EXTI0_IRQHandler(void);
extern @far @interrupt void EXTI1_IRQHandler(void);
extern @far @interrupt void EXTI2_IRQHandler(void);
extern @far @interrupt void EXTI3_IRQHandler(void);
extern @far @interrupt void EXTI4_IRQHandler(void);
extern @far @interrupt void EXTI5_IRQHandler(void);
extern @far @interrupt void EXTI6_IRQHandler(void);
extern @far @interrupt void EXTI7_IRQHandler(void);
extern @far @interrupt void LCD_AES_IRQHandler(void);
extern @far @interrupt void SWITCH_CSS_BREAK_DAC_IRQHandler(void);
extern @far @interrupt void ADC1_COMP_IRQHandler(void);
extern @far @interrupt void TIM2_UPD_OVF_TRG_BRK_USART2_TX_IRQHandler(void);
extern @far @interrupt void TIM2_CC_USART2_RX_IRQHandler(void);
extern @far @interrupt void TIM3_UPD_OVF_TRG_BRK_USART3_TX_IRQHandler(void);
extern @far @interrupt void TIM3_CC_USART3_RX_IRQHandler(void);
extern @far @interrupt void TIM1_UPD_OVF_TRG_COM_IRQHandler(void);
extern @far @interrupt void TIM1_CC_IRQHandler(void);
extern @far @interrupt void TIM4_UPD_OVF_TRG_IRQHandler(void);
extern @far @interrupt void SPI1_IRQHandler(void);
extern @far @interrupt void USART1_TX_TIM5_UPD_OVF_TRG_BRK_IRQHandler(void);
extern @far @interrupt void USART1_RX_TIM5_CC_IRQHandler(void);
extern @far @interrupt void I2C1_SPI2_IRQHandler(void);

/* 启动代码入口（复位必跳） */
extern void _stext();

/* 默认空中断：TLI等未单独实现的中断默认进入此处 */
@far @interrupt void NonHandledInterrupt(void)
{
    return;
}

/************************
 * 向量表本体（下标严格对应官方硬件地址）
 ************************/
struct interrupt_vector const _vectab[] = {
	{0x82, (interrupt_handler_t)_stext},                          /* 0  复位中断 RESET */
	{0x82, (interrupt_handler_t)TRAP_IRQHandler},                 /* 1  TRAP软件中断 */
	{0x82, NonHandledInterrupt},                                  /* 2  IRQ0  TLI 外部顶层中断 */
	{0x82, (interrupt_handler_t)FLASH_IRQHandler},                /* 3  IRQ1  FLASH */
	{0x82, (interrupt_handler_t)DMA1_CHANNEL0_1_IRQHandler},      /* 4  IRQ2  DMA1通道0/1 */
	{0x82, (interrupt_handler_t)DMA1_CHANNEL2_3_IRQHandler},      /* 5  IRQ3  DMA1通道2/3 */
	{0x82, (interrupt_handler_t)RTC_CSSLSE_IRQHandler},           /* 6  IRQ4  RTC/CSS_LSE */
	{0x82, (interrupt_handler_t)EXTIE_F_PVD_IRQHandler},          /* 7  IRQ5  外部中断E/F + PVD */
	{0x82, (interrupt_handler_t)EXTIB_G_IRQHandler},              /* 8  IRQ6  外部中断B/G */
	{0x82, (interrupt_handler_t)EXTID_H_IRQHandler},              /* 9  IRQ7  外部中断D/H */
	{0x82, (interrupt_handler_t)EXTI0_IRQHandler},                /* 10 IRQ8  外部中断0 */
	{0x82, (interrupt_handler_t)EXTI1_IRQHandler},                /* 11 IRQ9  外部中断1 */
	{0x82, (interrupt_handler_t)EXTI2_IRQHandler},                /* 12 IRQ10 外部中断2 */
	{0x82, (interrupt_handler_t)EXTI3_IRQHandler},                /* 13 IRQ11 外部中断3 */
	{0x82, (interrupt_handler_t)EXTI4_IRQHandler},                /* 14 IRQ12 外部中断4 */
	{0x82, (interrupt_handler_t)EXTI5_IRQHandler},                /* 15 IRQ13 外部中断5 */
	{0x82, (interrupt_handler_t)EXTI6_IRQHandler},                /* 16 IRQ14 外部中断6 */
	{0x82, (interrupt_handler_t)EXTI7_IRQHandler},                /* 17 IRQ15 外部中断7 */
	{0x82, (interrupt_handler_t)LCD_AES_IRQHandler},              /* 18 IRQ16 LCD / AES */
	{0x82, (interrupt_handler_t)SWITCH_CSS_BREAK_DAC_IRQHandler}, /* 19 IRQ17 时钟切换/CSS/TIM1刹车/DAC */
	{0x82, (interrupt_handler_t)ADC1_COMP_IRQHandler},            /* 20 IRQ18 ADC1 / 比较器 */
	{0x82, (interrupt_handler_t)TIM2_UPD_OVF_TRG_BRK_USART2_TX_IRQHandler}, /* 21 IRQ19 TIM2更新 + USART2发送 */
	{0x82, (interrupt_handler_t)TIM2_CC_USART2_RX_IRQHandler},    /* 22 IRQ20 TIM2捕获 + USART2接收 */
	{0x82, (interrupt_handler_t)TIM3_UPD_OVF_TRG_BRK_USART3_TX_IRQHandler}, /* 23 IRQ21 TIM3更新 + USART3发送 */
	{0x82, (interrupt_handler_t)TIM3_CC_USART3_RX_IRQHandler},    /* 24 IRQ22 TIM3捕获 + USART3接收 */
	{0x82, (interrupt_handler_t)TIM1_UPD_OVF_TRG_COM_IRQHandler}, /* 25 IRQ23 TIM1更新/换向 */
	{0x82, (interrupt_handler_t)TIM1_CC_IRQHandler},              /* 26 IRQ24 TIM1捕获比较 */
	{0x82, (interrupt_handler_t)TIM4_UPD_OVF_TRG_IRQHandler},     /* 27 IRQ25 TIM4更新 */
	{0x82, (interrupt_handler_t)SPI1_IRQHandler},                 /* 28 IRQ26 SPI1 */
	{0x82, (interrupt_handler_t)USART1_TX_TIM5_UPD_OVF_TRG_BRK_IRQHandler}, /* 29 IRQ27 USART1发送 + TIM5更新 */
	{0x82, (interrupt_handler_t)USART1_RX_TIM5_CC_IRQHandler},    /* 30 IRQ28 USART1接收 + TIM5捕获 */
	{0x82, (interrupt_handler_t)I2C1_SPI2_IRQHandler},            /* 31 IRQ29 I2C1 / SPI2 */
};
