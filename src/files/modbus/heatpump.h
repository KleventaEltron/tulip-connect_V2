#ifndef _HEATPUMP_H    /* Guard against multiple inclusion */
#define _HEATPUMP_H

#include "heatpump_parameters.h"
#include "../../app_heatpump_comm.h"

/* Optional read-only notification after an existing validated Modbus block has
 * been stored. Callback must return promptly; never change communication state. */
typedef void (*HEATPUMP_READ_OBSERVER)(void *user,uint8_t device,uint16_t first,uint16_t count);
bool Heatpump_RegisterReadObserver(HEATPUMP_READ_OBSERVER observer,void *user);
void ParseHeatpumpData(uint8_t * txBufferHeatpump, uint8_t * rxBufferHeatpump);
void FillTxBuffer(uint8_t * txBuffer);
void FillBufferWithStartupSettings(bool doFirstTimeHeatpumpCommunicationSettings);
void CheckHeatpumpStaticSettings();
char * getHeatpumpStateToString(APP_HEATPUMP_COMM_STATES logState);
void ResetHeatpumpSettingRetryCounter(void);

#endif /* _HEATPUMP_H */