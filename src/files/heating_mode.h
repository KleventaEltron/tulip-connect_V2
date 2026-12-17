#ifndef HEATING_MODE_H   
#define HEATING_MODE_H


#ifdef __cplusplus
extern "C" {
#endif
    
#include <stddef.h>                    
#include <stdbool.h>                   
#include <stdlib.h>                   
#include <string.h>
#include <stdio.h>
#include "definitions.h"   
    
    
void HEATING_MODE_Initialize ( void );
void HEATING_MODE_Tasks ( void );
   
/* Read-only thresholds used by normal heating-buffer control, in 0.1 C.
 * False outside active buffer-regulated heating or when inputs are invalid. */
bool HEATING_MODE_GetBufferBand(int16_t *minimumDeciC,int16_t *maximumDeciC);
bool getHeatingElementBoolFromHeatingMode();
const char * getHeatingStateToString();

#ifdef __cplusplus
}
#endif

#endif 
