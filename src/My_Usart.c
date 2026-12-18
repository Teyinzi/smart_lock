#include "My_Usart.h"

void USART3_Init_57600(void)
{
    GPIO_Init(GPIOG, GPIO_Pin_1, GPIO_Mode_Out_PP_High_Fast);
    GPIO_Init(GPIOG, GPIO_Pin_0, GPIO_Mode_In_PU_No_IT);
    CLK_PeripheralClockConfig(CLK_Peripheral_USART3, ENABLE);
    USART_Init(USART3, 57600, USART_WordLength_8b, USART_StopBits_1, USART_Parity_No, USART_Mode_Tx | USART_Mode_Rx);
    USART_Cmd(USART3, ENABLE);

    ITC_SetSoftwarePriority(TIM3_CC_USART3_RX_IRQn, ITC_PriorityLevel_2);

    // USART_ITConfig(USART3, USART_IT_TC, ENABLE);
    USART_ITConfig(USART3, USART_IT_IDLE, ENABLE);
    USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);
}

static void USARTx_SendByte(USART_TypeDef *USARTx, uint8_t buf)
{
    while (USART_GetFlagStatus(USARTx, USART_FLAG_TXE) == RESET)
        ;
    USART_SendData8(USARTx, buf);
}

void USARTx_SendString(USART_TypeDef *USARTx, uint8_t *buf, uint16_t len)
{
    uint16_t i;
    for (i = 0; i < len; i++)
    {
        USARTx_SendByte(USARTx, (uint8_t)buf[i]);
    }
}