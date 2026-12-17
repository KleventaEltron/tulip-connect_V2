#ifndef S2_PAIRING_H
#define S2_PAIRING_H
#include "s2_session.h"
#include "s2_connection.h"
#define S2_PAIR_URL_MAX 191
#define S2_PAIR_NODE_MAX 4
typedef enum {
    S2_PAIR_NONE = 0,
    S2_PAIR_INSPECT,
    S2_PAIR_PREPARE,
    S2_PAIR_PAIR,
    S2_PAIR_CANCEL,
    S2_PAIR_UNPAIR
} S2_PAIR_ACTION;
typedef struct {
    uint8_t request[16];
    uint32_t serial, expires;
    S2_PAIR_ACTION action;
    char url[192], host[64], node[37], code[98];
    uint16_t port;
    uint32_t ipv4;
    bool wan;
} S2_PAIR_COMMAND;
typedef struct {
    char id[37], name[65];
} S2_PAIR_NODE;
typedef enum {
    S2_PAIR_IDLE = 0,
    S2_PAIR_VERSIONS,
    S2_PAIR_ENDPOINT,
    S2_PAIR_NODES,
    S2_PAIR_PREPARING,
    S2_PAIR_REQUESTING,
    S2_PAIR_DETAILS,
    S2_PAIR_SESSION_VERSIONS,
    S2_PAIR_FINALIZING,
    S2_PAIR_ABORTING,
    S2_PAIR_CANCELLING,
    S2_PAIR_UNPAIR_VERSIONS,
    S2_PAIR_UNPAIRING,
    S2_PAIR_COMPLETE,
    S2_PAIR_FAILED
} S2_PAIR_STEP;
typedef enum {
    S2_PAIR_OK = 0,
    S2_PAIR_INVALID,
    S2_PAIR_STALE,
    S2_PAIR_CLOCK,
    S2_PAIR_UNSUPPORTED,
    S2_PAIR_NETWORK,
    S2_PAIR_TLS,
    S2_PAIR_CERTIFICATE_CHANGED,
    S2_PAIR_API_VERSION,
    S2_PAIR_LIMIT,
    S2_PAIR_PROTOCOL,
    S2_PAIR_NO_NODE,
    S2_PAIR_WRONG_ROLE,
    S2_PAIR_INVALID_CODE,
    S2_PAIR_INCOMPATIBLE,
    S2_PAIR_TIMEOUT,
    S2_PAIR_STORAGE,
    S2_PAIR_REMOTE,
    S2_PAIR_UNPAIR_FAILED,
    S2_PAIR_UNCERTAIN
} S2_PAIR_ERROR;
typedef struct {
    void *user;
    bool (*random)(void *, uint8_t *, size_t);
    bool (*hmac)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t[32]);
} S2_PAIR_CRYPTO;
typedef struct {
    S2_PAIR_COMMAND command;
    S2_PAIR_CRYPTO crypto;
    S2_PAIR_STEP step;
    S2_PAIR_ERROR error;
    char client[37], remote[37], alias[33], token[65], attempt[257], sessionBase[192],
        sessionHost[64], sessionPath[48], accessToken[257];
    uint8_t challenge[32], response[32], leaf[32], root[32], sessionRoot[32];
    uint32_t started;
    uint16_t sessionPort;
    bool attemptStarted, sent, peerSeen, authenticated, finalizeSent;
    S2_PAIR_NODE nodes[4];
    size_t nodeCount;
} S2_PAIRING;
bool S2_PAIR_ParseCommand(const cJSON *, uint32_t nowUtc, S2_PAIR_COMMAND *);
bool S2_PAIR_URL(const char *, char host[64], uint16_t *, char path[96], bool pairing);
bool S2_PAIR_Begin(S2_PAIRING *, const S2_PAIR_COMMAND *, const char client[37],
                   const S2_PAIR_CRYPTO *);
bool S2_PAIR_SetPeer(S2_PAIRING *, const uint8_t leaf[32], const uint8_t root[32],
                     bool publicVerified);
bool S2_PAIR_Request(S2_PAIRING *, S2_SESSION_REQUEST *, uint32_t nowMs);
bool S2_PAIR_Response(S2_PAIRING *, unsigned, const char *, size_t, uint32_t nowMs);
void S2_PAIR_Tasks(S2_PAIRING *, uint32_t nowMs);
void S2_PAIR_Fail(S2_PAIRING *, S2_PAIR_ERROR);
void S2_PAIR_Clear(S2_PAIRING *);
#endif
