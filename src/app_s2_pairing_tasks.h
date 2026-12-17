#ifndef APP_S2_PAIRING_TASKS_H
#define APP_S2_PAIRING_TASKS_H
#include "app_s2_session_tasks.h"
#include "files/cJSON.h"
void APP_S2_PAIRING_Initialize(APP_S2_SESSION_WORKSPACE *);
bool APP_S2_PAIRING_Accept(const cJSON *);
void APP_S2_PAIRING_Tasks(void);
bool APP_S2_PAIRING_BlocksSession(void);
bool APP_S2_PAIRING_PollDue(void);
void APP_S2_PAIRING_Polled(void);
bool APP_S2_PAIRING_StatusPending(void);
size_t APP_S2_PAIRING_Status(char *, size_t, uint32_t *);
void APP_S2_PAIRING_StatusAck(uint32_t);
#endif
