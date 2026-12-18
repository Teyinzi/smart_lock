#include "My_Other.h"
// #include "My_Beep.h"
// #include "My_Finger.h"
#include "My_I2C_TCH.h"
// #include "My_Motor.h"
// #include "stm8l15x_itc.h"
// #include <stdint.h>
// #include <string.h>

int main(void)
{
    v_All_Init();

    while (1)
    {
        v_Main_StateMachine();
    }
}

#ifdef USE_FULL_ASSERT

/**
 * @brief  Reports the name of the source file and the source line number
 *   where the assert_param error has occurred.
 * @param  file: pointer to the source file name
 * @param  line: assert_param error line source number
 * @retval None
 */
static void assert_failed(uint8_t *file, uint32_t line)
{
    /* User can add his own implementation to report the file name and line
       number, ex: printf("Wrong parameters value: file %s on line %d\r\n",
       file, line) */

    /* Infinite loop */
    while (1)
    {
    }
}
#endif
