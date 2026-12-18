#include "My_Beep.h"
#include "My_Other.h"
#include "stm8l15x.h"

/**
 * @brief
 *
 */
void v_Beep_Init(void) {
  GPIO_Init(GPIOC, GPIO_Pin_7, GPIO_Mode_Out_PP_High_Fast);
}

/**
 * @brief 短滴
 *
 */
void v_Beep_Short(void) {
  uint16_t i = 0;
  for (i = 0; i < 30000; i++) {
    GPIO_ToggleBits(GPIOC, GPIO_Pin_7);
  }
}

/**
 * @brief 长嘟
 *
 */
void v_Beep_Error(void) {
  uint16_t i = 0;
  for (i = 0; i < 20000; i++) {
    GPIO_ToggleBits(GPIOC, GPIO_Pin_7);
  }
  delay(200);
  for (i = 0; i < 20000; i++) {
    GPIO_ToggleBits(GPIOC, GPIO_Pin_7);
  }
}
