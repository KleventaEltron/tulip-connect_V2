#ifndef S2_CONNECTION_H
#define S2_CONNECTION_H
#include "s2_installation.h"
#include "../cJSON.h"
#define S2_CONNECTION_CA_MAX 448
#define S2_CONNECTION_REPORT_WORDS 26
#define S2_CONNECTION_RECORD_SIZE SEEP_S2_CONNECTION_RECORD_SIZE
typedef struct {
    uint8_t request[16], client[16], server[16], bootstrap[32], digest[32], epoch[16];
    char host[64], path[48];
    uint32_t ipv4;
    uint16_t port, caLength;
    uint8_t ca[S2_CONNECTION_CA_MAX];
    bool reset, seeded;
    uint8_t trustMode;
} S2_CONNECTION_VALUES;
typedef struct {
    bool (*hash)(const void *, size_t, uint8_t[32]);
    bool (*trust)(const uint8_t *, size_t);
} S2_CONNECTION_CRYPTO;
typedef struct {
    S2_INSTALLATION_IO io;
    S2_CONNECTION_CRYPTO crypto;
    S2_CONNECTION_VALUES value;
    uint32_t generation;
    int active;
    S2_INSTALLATION_RESULT result;
} S2_CONNECTION_STORE;
bool S2_CONNECTION_Parse(const cJSON *, const S2_CONNECTION_CRYPTO *, S2_CONNECTION_VALUES *);
bool S2_CONNECTION_Load(S2_CONNECTION_STORE *, const S2_INSTALLATION_IO *,
                        const S2_CONNECTION_CRYPTO *);
bool S2_CONNECTION_Save(S2_CONNECTION_STORE *, const S2_CONNECTION_VALUES *);
bool S2_CONNECTION_PublicDigest(const S2_CONNECTION_CRYPTO *, const S2_CONNECTION_VALUES *,
                                uint8_t[32]);
bool S2_CONNECTION_Delete(S2_CONNECTION_STORE *);
bool S2_CONNECTION_MarkSeeded(S2_CONNECTION_STORE *);
void S2_CONNECTION_UUID(const uint8_t[16], char[37]);
void S2_CONNECTION_Base64(const uint8_t *, size_t, char *);
#endif
