#ifndef S2_INSTALLATION_SAME54_H
#define S2_INSTALLATION_SAME54_H
#include "s2_installation.h"
#include "s2_token_store_same54.h"
/* Same bounded hardware policy as token storage; no token bytes are accessed. */
typedef S2_TOKEN_STORE_SAME54 S2_INSTALLATION_SAME54;
bool S2_INSTALLATION_SAME54_Init(S2_INSTALLATION_SAME54 *,S2_INSTALLATION_IO *);
void S2_INSTALLATION_SAME54_Disable(S2_INSTALLATION_SAME54 *);
bool S2_INSTALLATION_EnsureLoaded(void);
bool S2_INSTALLATION_Apply(const S2_INSTALLATION_VALUES *);
bool S2_INSTALLATION_Current(S2_INSTALLATION_VALUES *);
bool S2_INSTALLATION_ApplyBatch(const S2_INSTALLATION_BATCH *,S2_INSTALLATION_VALUES *applied);
/* Runtime is independent of persisted enablement and never enables actuation. */
typedef enum {S2_RUNTIME_DISABLED=0,S2_RUNTIME_WAITING,S2_RUNTIME_CONNECTED,
    S2_RUNTIME_BLOCKED,S2_RUNTIME_UNAVAILABLE} S2_INSTALLATION_RUNTIME;
void S2_INSTALLATION_SetRuntime(S2_INSTALLATION_RUNTIME);
bool S2_INSTALLATION_Report(uint16_t words[S2_INSTALLATION_REPORT_WORDS]);
#endif
