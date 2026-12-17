#ifndef APP_S2_COMM_TEST_H
#define APP_S2_COMM_TEST_H
#include <stdint.h>
/* Passive notification after ADC conversion; never drives outputs. */
void APP_S2_COMM_TEST_ObserveHeatingTemperature(int16_t deciC);
void APP_S2_COMM_TEST_Initialize(void);
void APP_S2_COMM_TEST_Tasks(void);
void APP_S2_COMM_TEST_ApplyEnablePolicy(void);
#endif
