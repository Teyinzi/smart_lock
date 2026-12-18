#ifndef MY_USART_H
#define MY_USART_H

#include "stm8l15x.h"

void USART3_Init_57600(void);
void USARTx_SendString(USART_TypeDef *USARTx, uint8_t *buf, uint16_t len);

#endif //MY_USART_H