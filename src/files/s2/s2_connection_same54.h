#ifndef S2_CONNECTION_SAME54_H
#define S2_CONNECTION_SAME54_H
#include "s2_connection.h"
#include "s2_installation_same54.h"
bool S2_CONNECTION_EnsureLoaded(void);
bool S2_CONNECTION_ApplyJson(const cJSON *);
const S2_CONNECTION_VALUES *S2_CONNECTION_Current(void);
/* Owner must stop the old session before preparing a changed configuration. */
bool S2_CONNECTION_PrepareTokens(void);
const S2_TOKEN_STORE *S2_CONNECTION_Tokens(void);
bool S2_CONNECTION_AdoptPair(const uint8_t request[16], const char *host, uint16_t port,
                             const char *apiPath, uint32_t ipv4, const char *client,
                             const char *server, const char *accessToken, bool wan,
                             const uint8_t root[32], const uint8_t pairingRoot[32],
                             const char *pairingUrl);
bool S2_CONNECTION_Unpaired(void);
void S2_CONNECTION_Report(uint16_t words[S2_CONNECTION_REPORT_WORDS]);
#endif
