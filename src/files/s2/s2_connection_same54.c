#include "s2_connection_same54.h"
#include <files/s2/s2_token_store_same54_hw.h>
#include <string.h>
#include "configuration.h"
#include "wolfssl/ssl.h"
#include "wolfssl/wolfcrypt/hash.h"
#include "s2_comm_test_config.h"
typedef char layout_check
    [(SEEP_ADDR_S2_CONNECTION_SLOT0 >=
          SEEP_ADDR_S2_INSTALLATION_SLOT1 + S2_INSTALLATION_RECORD_SIZE &&
      SEEP_ADDR_S2_CONNECTION_SLOT0 + S2_CONNECTION_RECORD_SIZE <= SEEP_ADDR_S2_TOKEN_SLOT0 &&
      SEEP_ADDR_S2_CONNECTION_SLOT1 >= SEEP_ADDR_S2_TOKEN_SLOT1 + SEEP_S2_TOKEN_SLOT_SPAN &&
      SEEP_ADDR_S2_CONNECTION_SLOT1 + S2_CONNECTION_RECORD_SIZE <= SEEP_FINAL_BYTE_INDEX + 1)
         ? 1
         : -1];
typedef struct {
    uint64_t start, limit;
    unsigned polls;
} DEADLINE;
static bool fail(S2_INSTALLATION_SAME54 *s, S2_SEE_ERROR error) {
    s->error = error;
    return false;
}
static bool begin(S2_INSTALLATION_SAME54 *s, DEADLINE *d) {
    uint32_t hz;
    if (!s || !s->initialized) {
        if (s)
            s->error = S2_SEE_DISABLED;
        return false;
    }
    hz = S2_SEE_HW_Frequency();
    if (!hz)
        return fail(s, S2_SEE_CONFIGURATION);
    s->error = S2_SEE_OK;
    d->start = S2_SEE_HW_Now();
    d->limit = ((uint64_t)hz * S2_SEE_TIMEOUT_MS + 999u) / 1000u;
    d->polls = 0;
    return true;
}
static bool waitReady(S2_INSTALLATION_SAME54 *s, DEADLINE *d, bool complete, bool durable) {
    for (;;) {
        S2_SEE_HW_STATE st = S2_SEE_HW_State();
        if (!st.configured)
            return fail(s, S2_SEE_CONFIGURATION);
        if (st.locked)
            return fail(s, S2_SEE_LOCKED);
        if (st.controllerError)
            return fail(s, S2_SEE_CONTROLLER_ERROR);
        if (++d->polls > S2_SEE_POLL_LIMIT || S2_SEE_HW_Now() - d->start >= d->limit)
            return fail(s, S2_SEE_TIMEOUT);
        if (!st.busy && st.ready && (!complete || st.complete) && (!durable || !st.loaded))
            return true;
    }
}
static bool range(S2_INSTALLATION_SAME54 *s, unsigned slot, size_t offset, size_t length) {
    if (slot > 1 || offset > S2_CONNECTION_RECORD_SIZE ||
        length > S2_CONNECTION_RECORD_SIZE - offset)
        return fail(s, S2_SEE_ARGUMENT);
    return true;
}
static size_t address(unsigned slot, size_t offset) {
    return (slot ? SEEP_ADDR_S2_CONNECTION_SLOT1 : SEEP_ADDR_S2_CONNECTION_SLOT0) + offset;
}
static bool readBytes(void *user, unsigned slot, size_t offset, void *data, size_t length) {
    S2_INSTALLATION_SAME54 *s = user;
    DEADLINE d;
    size_t i;
    if (!begin(s, &d))
        return false;
    if ((!data && length) || !range(s, slot, offset, length))
        return fail(s, S2_SEE_ARGUMENT);
    for (i = 0; i < length; i++) {
        if (!waitReady(s, &d, false, false))
            return false;
        ((uint8_t *)data)[i] = S2_SEE_HW_Read(address(slot, offset + i));
    }
    return true;
}
static bool writeBytes(void *user, unsigned slot, size_t offset, const void *data, size_t length) {
    S2_INSTALLATION_SAME54 *s = user;
    DEADLINE d;
    size_t i;
    if (!begin(s, &d))
        return false;
    if ((!data && length) || !range(s, slot, offset, length))
        return fail(s, S2_SEE_ARGUMENT);
    for (i = 0; i < length; i++) {
        size_t at = address(slot, offset + i);
        uint8_t value = ((const uint8_t *)data)[i];
        if (!waitReady(s, &d, false, false))
            return false;
        if (S2_SEE_HW_Read(at) == value)
            continue; /* Avoid unnecessary wear. */
        S2_SEE_HW_ClearComplete();
        S2_SEE_HW_Write(at, value);
        if (!waitReady(s, &d, true, false))
            return false;
        if (S2_SEE_HW_Read(at) != value)
            return fail(s, S2_SEE_VERIFY_ERROR);
    }
    return true;
}
static bool syncBytes(void *user) {
    S2_INSTALLATION_SAME54 *s = user;
    DEADLINE d;
    S2_SEE_HW_STATE st;
    if (!begin(s, &d) || !waitReady(s, &d, false, false))
        return false;
    st = S2_SEE_HW_State();
    if (st.loaded) {
        /* SEEWRC acknowledges AHB writes, not a new completion requirement
         * for SEEFLUSH. Require drained LOAD, no BUSY and command-ready. */
        S2_SEE_HW_Flush();
        return waitReady(s, &d, false, true);
    }
    return waitReady(s, &d, false, true);
}
static bool connectionHardwareInit(S2_INSTALLATION_SAME54 *s, S2_INSTALLATION_IO *io) {
    DEADLINE d;
    if (io)
        memset(io, 0, sizeof(*io));
    if (!s)
        return false;
    memset(s, 0, sizeof(*s));
    if (!io)
        return fail(s, S2_SEE_ARGUMENT);
    s->initialized = true;
    if (!begin(s, &d) || !waitReady(s, &d, false, false)) {
        s->initialized = false;
        return false;
    }
    io->user = s;
    io->read = readBytes;
    io->write = writeBytes;
    io->sync = syncBytes;
    return true;
}

static S2_INSTALLATION_SAME54 endpointBackend;
static S2_CONNECTION_STORE endpoint;
/* Main-loop-only staging shared by legacy import and genuine pairing. */
static S2_CONNECTION_VALUES candidate;
static S2_TOKEN_STORE_SAME54 tokenBackend;
static S2_TOKEN_STORE tokens;
static bool loaded, attempted, tokenReady, prepareAttempted;
static uint64_t lastPrepare;
static uint64_t lastAttempt;
static unsigned pairingState;
static void clear(void *p, size_t n) {
    volatile uint8_t *b = p;
    while (n--)
        *b++ = 0;
}
static bool hash(const void *p, size_t n, uint8_t out[32]) {
    return n <= UINT32_MAX && wc_Sha256Hash((const byte *)p, (word32)n, out) == 0;
}
static bool trust(const uint8_t *p, size_t n) {
    WOLFSSL_CTX *ctx;
    bool ok = false;
    if (wolfSSL_Init() != WOLFSSL_SUCCESS)
        return false;
    ctx = wolfSSL_CTX_new(wolfTLSv1_2_client_method());
    if (ctx) {
        ok = wolfSSL_CTX_load_verify_buffer(ctx, p, (long)n, SSL_FILETYPE_ASN1) == WOLFSSL_SUCCESS;
        wolfSSL_CTX_free(ctx);
    }
    wolfSSL_Cleanup();
    return ok;
}
bool S2_CONNECTION_EnsureLoaded(void) {
    S2_INSTALLATION_IO io;
    S2_CONNECTION_CRYPTO crypto = {hash, trust};
    uint64_t now;
    uint32_t hz;
    if (loaded)
        return true;
    now = S2_SEE_HW_Now();
    hz = S2_SEE_HW_Frequency();
    if (attempted && hz && now - lastAttempt < (uint64_t)hz * 60)
        return false;
    attempted = true;
    lastAttempt = now;
    if (!connectionHardwareInit(&endpointBackend, &io))
        return false;
    loaded = S2_CONNECTION_Load(&endpoint, &io, &crypto);
    return loaded;
}
const S2_CONNECTION_VALUES *S2_CONNECTION_Current(void) {
    return loaded && endpoint.active >= 0 && endpoint.value.trustMode != 255 ? &endpoint.value
                                                                             : NULL;
}
bool S2_CONNECTION_ApplyJson(const cJSON *j) {
    S2_CONNECTION_CRYPTO crypto = {hash, trust};
    bool ok, repeated;
    if (!S2_CONNECTION_Parse(j, &crypto, &candidate))
        return false;
    if (!S2_CONNECTION_EnsureLoaded()) {
        clear(&candidate, sizeof(candidate));
        return false;
    }
    repeated = endpoint.active >= 0 && !memcmp(endpoint.value.request, candidate.request, 16);
    ok = S2_CONNECTION_Save(&endpoint, &candidate);
    clear(&candidate, sizeof(candidate));
    if (!ok) {
        loaded = false;
        tokenReady = false;
        pairingState = 3;
        return false;
    }
    if (!repeated) {
        tokenReady = false;
        prepareAttempted = false;
        pairingState = 2;
    }
    return true;
}
bool S2_CONNECTION_PrepareTokens(void) {
    uint8_t input[80], binding[32];
    S2_TOKEN_STORE_IO io;
    S2_SESSION_TOKENS saved;
    S2_TOKEN_STORE_RESULT result;
    char initial[45];
    bool ok = false;
    if (!S2_CONNECTION_EnsureLoaded() || endpoint.active < 0 || endpoint.value.trustMode == 255)
        return false;
    if (tokenReady)
        return true;
    {
        uint64_t now = S2_SEE_HW_Now();
        uint32_t hz = S2_SEE_HW_Frequency();
        if (prepareAttempted && hz && now - lastPrepare < (uint64_t)hz * 60)
            return false;
        prepareAttempted = true;
        lastPrepare = now;
    }
    pairingState = 3;
    memcpy(input, endpoint.value.digest, 32);
    memcpy(input + 32, endpoint.value.bootstrap, 32);
    memcpy(input + 64, endpoint.value.epoch, 16);
    if (!hash(input, sizeof(input), binding) || !S2_TOKEN_STORE_SAME54_Init(&tokenBackend, &io) ||
        !S2_TOKEN_STORE_Init(&tokens, &io, binding))
        goto done;
    result = S2_TOKEN_STORE_Load(&tokens, &saved);
    if (endpoint.value.seeded) {
        if (result != S2_TOKEN_STORE_OK || !saved.count)
            goto done;
    } else if (endpoint.value.trustMode) {
        if (result != S2_TOKEN_STORE_OK || !saved.count || !S2_CONNECTION_MarkSeeded(&endpoint))
            goto done;
    } else {
        S2_CONNECTION_Base64(endpoint.value.bootstrap, 32, initial);
        if (!S2_TOKEN_STORE_Provision(&tokens, initial) || !S2_CONNECTION_MarkSeeded(&endpoint))
            goto done;
    }
    tokenReady = true;
    pairingState = 1;
    ok = true;
done:
    clear(input, sizeof(input));
    clear(binding, sizeof(binding));
    clear(initial, sizeof(initial));
    clear(&saved, sizeof(saved));
    return ok;
}
const S2_TOKEN_STORE *S2_CONNECTION_Tokens(void) {
    return tokenReady ? &tokens : NULL;
}
void S2_CONNECTION_Report(uint16_t words[S2_CONNECTION_REPORT_WORDS]) {
    unsigned i;
    bool ready = S2_CONNECTION_EnsureLoaded();
    memset(words, 0, sizeof(uint16_t) * S2_CONNECTION_REPORT_WORDS);
    words[0] = (uint16_t)(ready ? endpoint.result : S2_INSTALLATION_IO_ERROR);
    if (ready && endpoint.active >= 0 && endpoint.value.trustMode != 255) {
        for (i = 0; i < 8; i++)
            words[1 + i] = (uint16_t)(endpoint.value.request[i * 2] |
                                      (uint16_t)endpoint.value.request[i * 2 + 1] << 8);
        for (i = 0; i < 16; i++)
            words[9 + i] = (uint16_t)(endpoint.value.digest[i * 2] |
                                      (uint16_t)endpoint.value.digest[i * 2 + 1] << 8);
        words[25] = (uint16_t)(tokenReady ? 1 : pairingState ? pairingState : 2);
    }
}

static bool parseId(const char *s, uint8_t out[16]) {
    unsigned i = 0, k = 0;
    while (s && s[i] && k < 16) {
        if (s[i] == '-') {
            i++;
            continue;
        }
        char a = s[i++], b = s[i++];
        int x = a >= '0' && a <= '9' ? a - '0' : a >= 'a' && a <= 'f' ? a - 'a' + 10 : -1;
        int y = b >= '0' && b <= '9' ? b - '0' : b >= 'a' && b <= 'f' ? b - 'a' + 10 : -1;
        if (x < 0 || y < 0)
            return false;
        out[k++] = (uint8_t)(x * 16 + y);
    }
    return k == 16 && s[i] == 0;
}
bool S2_CONNECTION_AdoptPair(const uint8_t request[16], const char *host, uint16_t port,
                             const char *apiPath, uint32_t ipv4, const char *client,
                             const char *server, const char *accessToken, bool wan,
                             const uint8_t root[32], const uint8_t pairingRoot[32],
                             const char *pairingUrl) {
    S2_TOKEN_STORE_IO io;
    uint8_t binding[32], input[80];
    bool ok = false;
    if (!request || !root || !pairingRoot || !host || strlen(host) > 63 || !apiPath || strlen(apiPath) > 47 || !pairingUrl ||
        strlen(pairingUrl) > 191 || !accessToken || strlen(accessToken) > 256 ||
        !S2_CONNECTION_EnsureLoaded())
        return false;
    memset(&candidate, 0, sizeof(candidate));
    memcpy(candidate.request, request, 16);
    memcpy(candidate.epoch, request, 16);
    candidate.reset = true;
    strcpy(candidate.host, host);
    strcpy(candidate.path, apiPath);
    candidate.port = port;
    candidate.ipv4 = ipv4;
    candidate.trustMode = wan ? 2 : 1;
    candidate.caLength = 256;
    if (!parseId(client, candidate.client) || !parseId(server, candidate.server))
        goto done;
    memcpy(candidate.ca, root, 32);
    memcpy(candidate.ca + 224, pairingRoot, 32);
    strcpy((char *)candidate.ca + 32, pairingUrl);
    if (!S2_CONNECTION_PublicDigest(&endpoint.crypto, &candidate, candidate.digest))
        goto done;
    memcpy(input, candidate.digest, 32);
    memset(input + 32, 0, 32);
    memcpy(input + 64, candidate.epoch, 16);
    if (!hash(input, sizeof(input), binding) || !S2_TOKEN_STORE_SAME54_Init(&tokenBackend, &io) ||
        !S2_TOKEN_STORE_Init(&tokens, &io, binding) ||
        !S2_TOKEN_STORE_Provision(&tokens, accessToken))
        goto done;
    if (!S2_CONNECTION_Save(&endpoint, &candidate) || !S2_CONNECTION_MarkSeeded(&endpoint))
        goto done;
    tokenReady = true;
    pairingState = 1;
    ok = true;
done:
    clear(&candidate, sizeof(candidate));
    clear(binding, sizeof(binding));
    clear(input, sizeof(input));
    if (!ok) {
        loaded = false;
        tokenReady = false;
        pairingState = 3;
    }
    return ok;
}
bool S2_CONNECTION_Unpaired(void) {
    S2_TOKEN_STORE_IO io;
    if (!S2_CONNECTION_EnsureLoaded() || !S2_CONNECTION_Delete(&endpoint))
        return false;
    tokenReady = false;
    pairingState = 0;
    if (!S2_TOKEN_STORE_SAME54_Init(&tokenBackend, &io))
        return false;
    tokens.io = io;
    return S2_TOKEN_STORE_Erase(&tokens);
}
