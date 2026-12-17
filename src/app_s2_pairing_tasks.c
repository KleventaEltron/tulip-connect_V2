#include "app_s2_pairing_tasks.h"
#include "files/s2/s2_pairing.h"
#include "files/s2/s2_pair_receipt.h"
#include "files/s2/s2_connection_same54.h"
#include "files/crypto_random.h"
#include "files/network_manager.h"
#include "files/i2c/mac.h"
#include "definitions.h"
#include "wolfssl/wolfcrypt/hmac.h"
#include <stdio.h>
#include <string.h>
typedef enum { IDLE, RESOLVE, TLS_WAIT, EXCHANGE } IO_STATE;
/* Shared HTTPS workspace is borrowed only while the normal session is stopped. */
static APP_S2_SESSION_WORKSPACE *work;
static S2_PAIRING pair;
static S2_PAIR_RECEIPT receipt;
static IO_STATE ioState;
static bool loaded, queued, active, hold, dirty, registered, cancelCleanup, unpairLegacy, priorHold;
static uint32_t revision, ackRevision, phaseAt, operationAt, pollAt, windowAt;
static bool window;
static char state[16] = "idle", error[24] = "none", targetHost[64];
static uint16_t targetPort;
static uint32_t targetIp;
static uint32_t nowMs(void) {
    uint64_t n = SYS_TIME_Counter64Get();
    uint32_t hz = SYS_TIME_FrequencyGet();
    return hz ? (uint32_t)(n / hz * 1000u + n % hz * 1000u / hz) : 0;
}
static void erase(void *p, size_t n) {
    volatile uint8_t *b = p;
    while (n--)
        *b++ = 0;
}
static bool noText(void *u, const char *s, size_t n) {
    (void)u;
    (void)s;
    (void)n;
    return false;
}
static bool hmac(const uint8_t *key, size_t kn, const uint8_t *msg, size_t mn, uint8_t out[32]) {
    Hmac h;
    int result;
    if (kn > UINT32_MAX || mn > UINT32_MAX)
        return false;
    memset(&h, 0, sizeof(h));
    result = wc_HmacInit(&h, NULL, INVALID_DEVID);
    if (!result)
        result = wc_HmacSetKey(&h, WC_SHA256, key, (word32)kn);
    if (!result)
        result = wc_HmacUpdate(&h, msg, (word32)mn);
    if (!result)
        result = wc_HmacFinal(&h, out);
    wc_HmacFree(&h);
    return result == 0;
}
static void changed(const char *s, const char *e) {
    strcpy(state, s);
    strcpy(error, e);
    SYS_CONSOLE_PRINT("S2 PAIR STATUS: serial=%lu state=%s error=%s\r\n",(unsigned long)receipt.serial,s,e);
    revision++;
    dirty = true;
}
static void closeTransport(void) {
    if (work) {
        S2_HTTPS_Stop(&work->http);
        S2_TLS_Close(&work->httpsTls);
    }
    ioState = IDLE;
}
static const char *errorName(S2_PAIR_ERROR e) {
    static const char *names[] = {
        "none",        "invalid_command", "stale_command", "clock",
        "unsupported", "network",         "tls",           "certificate_changed",
        "api_version", "limit",           "protocol",      "no_node",
        "wrong_role",  "invalid_code",    "incompatible",  "timeout",
        "storage",     "remote",          "unpair_failed", "timeout"};
    return (unsigned)e < sizeof(names) / sizeof(names[0]) ? names[e] : "protocol";
}
static void terminal(bool success) {
    const char *s = "failed";
    S2_PAIR_ACTION action = (S2_PAIR_ACTION)receipt.action;
    if(!success)SYS_CONSOLE_PRINT("S2 PAIR FAILURE: serial=%lu step=%u io=%u peer=%s:%u ip=%u.%u.%u.%u TLS=%u wolf=%d HTTP=%u\r\n",
        (unsigned long)receipt.serial,(unsigned)pair.step,(unsigned)ioState,targetHost,(unsigned)targetPort,
        (unsigned)(targetIp&255),(unsigned)((targetIp>>8)&255),(unsigned)((targetIp>>16)&255),(unsigned)(targetIp>>24),
        work?(unsigned)work->httpsTls.error:0,work?work->httpsTls.wolfError:0,work?work->http.httpStatus:0);
    closeTransport();
    active = queued = false;
    if (success) {
        switch (action) {
        case S2_PAIR_INSPECT:
            s = "inspected";
            break;
        case S2_PAIR_PREPARE:
            s = "prepared";
            break;
        case S2_PAIR_PAIR:
            s = "paired";
            break;
        case S2_PAIR_CANCEL:
            s = "cancelled";
            break;
        case S2_PAIR_UNPAIR:
            s = "unpaired";
            break;
        default:
            break;
        }
    } else if (pair.error == S2_PAIR_UNCERTAIN)
        s = "uncertain";
    /* Lost finalize/unpair responses cannot prove which remote relation exists. */
    hold = receipt.hold != 0;
    if (action == S2_PAIR_PAIR)
        hold = !success && (priorHold || pair.finalizeSent || pair.error == S2_PAIR_STORAGE ||
                            pair.error == S2_PAIR_UNCERTAIN);
    if (action == S2_PAIR_UNPAIR)
        hold = !success;
    receipt.state = success ? 2 : 3;
    receipt.error = (uint8_t)pair.error;
    receipt.hold = hold;
    if (!S2_PAIR_RECEIPT_Save(&receipt)) {
        hold = true;
        pair.error = S2_PAIR_STORAGE;
        success = false;
        s = "uncertain";
    }
    changed(s, success ? "none" : errorName(pair.error));
    erase(pair.token, sizeof(pair.token));
    erase(pair.command.code, sizeof(pair.command.code));
    erase(pair.attempt, sizeof(pair.attempt));
    erase(pair.accessToken, sizeof(pair.accessToken));
    if (action == S2_PAIR_CANCEL || action == S2_PAIR_UNPAIR) {
        window = false;
        pair.command.url[0] = 0;
    }
    cancelCleanup = false;
}
static void down(void) {
    if (active) {
        S2_PAIR_Fail(&pair, pair.finalizeSent ? S2_PAIR_UNCERTAIN : S2_PAIR_NETWORK);
        terminal(false);
    }
}
void APP_S2_PAIRING_Initialize(APP_S2_SESSION_WORKSPACE *w) {
    work = w;
    registered = NETWORK_MANAGER_RegisterDownCallback(down);
    loaded = S2_PAIR_RECEIPT_Load(&receipt);
    if (!loaded) {
        hold = true;
        changed("failed", "storage");
        return;
    }
    if (receipt.serial) {
        const S2_CONNECTION_VALUES *ep;
        hold = receipt.hold != 0;
        S2_CONNECTION_EnsureLoaded();
        ep = S2_CONNECTION_Current();
        /* Adoption is reached only after a positive finalize response. The endpoint
         * request UUID proves that outcome even if the final receipt write lost power. */
        if (receipt.action == S2_PAIR_PAIR && ep && ep->trustMode &&
            !memcmp(ep->request, receipt.request, 16) && S2_CONNECTION_PrepareTokens()) {
            pair.command.action = S2_PAIR_PAIR;
            pair.command.wan = ep->trustMode == 2;
            strcpy(pair.command.url, (const char *)ep->ca + 32);
            S2_CONNECTION_UUID(ep->server, pair.remote);
            char base[48];
            strcpy(base, ep->path);
            size_t n = strlen(base);
            if (n >= 2)
                base[n - 2] = 0;
            snprintf(pair.sessionBase, sizeof(pair.sessionBase), "https://%s:%u%s", ep->host,
                     ep->port, base);
            hold = false;
            if (receipt.state != 2) {
                receipt.state = 2;
                receipt.hold = 0;
                receipt.error = 0;
                if (!S2_PAIR_RECEIPT_Save(&receipt)) {
                    hold = true;
                    changed("uncertain", "storage");
                    return;
                }
            }
            changed("paired", "none");
            return;
        }
        if (receipt.action == S2_PAIR_UNPAIR && !ep && S2_CONNECTION_Unpaired()) {
            hold = false;
            if (receipt.state != 2) {
                receipt.state = 2;
                receipt.hold = 0;
                receipt.error = 0;
                if (!S2_PAIR_RECEIPT_Save(&receipt)) {
                    hold = true;
                    changed("uncertain", "storage");
                    return;
                }
            }
            changed("unpaired", "none");
            return;
        }
        if (receipt.state == 1) {
            hold = hold || receipt.action == S2_PAIR_PAIR || receipt.action == S2_PAIR_UNPAIR;
            receipt.state = 3;
            receipt.hold = hold;
            receipt.error = S2_PAIR_NETWORK;
            if (!S2_PAIR_RECEIPT_Save(&receipt))
                hold = true;
        }
        changed("interrupted", "network");
    }
}
bool APP_S2_PAIRING_BlocksSession(void) {
    return queued || active || hold;
}
bool APP_S2_PAIRING_Accept(const cJSON *j) {
    bool previousHold = hold, wasOperating = active || queued;
    S2_PAIR_COMMAND cmd;
    S2_PAIR_CRYPTO crypto = {NULL, TULIP_CryptoRandom, hmac};
    char client[37];
    uint8_t identity[16] = {0};
    const cJSON *seq = cJSON_GetObjectItemCaseSensitive(j, "serial"),
                *id = cJSON_GetObjectItemCaseSensitive(j, "request_id");
    char old[37];
    if (!loaded || !registered || !work)
        return false;
    S2_CONNECTION_UUID(receipt.request, old);
    /* Accepted delivery retries may arrive after expiry; never reuse their code. */
    if (receipt.serial && cJSON_IsNumber(seq) && seq->valuedouble == receipt.serial &&
        cJSON_IsString(id) && !strcmp(id->valuestring, old)) {
        dirty = true;
        return true;
    }
    if (!S2_PAIR_ParseCommand(j, TCPIP_SNTP_UTCSecondsGet(), &cmd) ||
        cmd.serial <= receipt.serial) {
        erase(&cmd, sizeof(cmd));
        return false;
    }
    if (!eui64Filled) {
        erase(&cmd, sizeof(cmd));
        return false;
    }
    /* RFC 9562 UUIDv8 custom namespace: retain all 64 EUI bits, with the
     * version/variant in separate bytes. Stable across reboot and firmware. */
    {
        unsigned zero = 0, ff = 0;
        for (unsigned i = 0; i < 8; i++) {
            zero |= eui64[i];
            ff |= eui64[i] ^ 255u;
        }
        if (!zero || !ff) {
            erase(&cmd, sizeof(cmd));
            return false;
        }
    }
    memcpy(identity, "tulip", 5);
    identity[6] = 0x80;
    identity[8] = 0x80;
    identity[7] = eui64[0];
    identity[9] = eui64[1];
    memcpy(identity + 10, eui64 + 2, 6);
    S2_CONNECTION_UUID(identity, client);
    if (cmd.action == S2_PAIR_CANCEL && wasOperating && receipt.action == S2_PAIR_PAIR &&
        !pair.finalizeSent)
        previousHold = priorHold;
    /* Commit a receipt before interrupting a session or sending a protocol action. */
    {
        S2_PAIR_RECEIPT next = receipt;
        memcpy(next.request, cmd.request, 16);
        next.serial = cmd.serial;
        next.expires = cmd.expires;
        next.action = (uint8_t)cmd.action;
        next.state = 1;
        next.error = 0;
        next.hold = previousHold || cmd.action == S2_PAIR_PAIR || cmd.action == S2_PAIR_UNPAIR;
        if (!S2_PAIR_RECEIPT_Save(&next)) {
            erase(&cmd, sizeof(cmd));
            return false;
        }
        receipt = next;
        priorHold = previousHold;
    }
    SYS_CONSOLE_PRINT("S2 PAIR COMMAND: serial=%lu action=%u host=%s port=%u route=%u.%u.%u.%u\r\n",
        (unsigned long)cmd.serial,(unsigned)cmd.action,cmd.host,(unsigned)cmd.port,
        (unsigned)(cmd.ipv4&255),(unsigned)((cmd.ipv4>>8)&255),(unsigned)((cmd.ipv4>>16)&255),(unsigned)(cmd.ipv4>>24));
    APP_S2_SESSION_Stop();
    closeTransport();
    active = false;
    hold = receipt.hold != 0;
    if (cmd.action == S2_PAIR_CANCEL) {
        bool uncertain = pair.finalizeSent && (wasOperating || previousHold);
        if (uncertain) {
            pair.error = S2_PAIR_UNCERTAIN;
            terminal(false);
            erase(&cmd, sizeof(cmd));
            return true;
        }
        /* A valid attempt is explicitly finalized unsuccessfully. A prepared node
         * is explicitly cancelled via the normative endpoint. No PIN is replayed. */
        if (pair.attempt[0] ||
            (pair.remote[0] && pair.command.url[0] && pair.command.action == S2_PAIR_PREPARE)) {
            pair.step = pair.attempt[0] ? S2_PAIR_ABORTING : S2_PAIR_CANCELLING;
            pair.sent = false;
            pair.command.action = S2_PAIR_CANCEL;
            pair.error = S2_PAIR_OK;
            cancelCleanup = true;
            erase(pair.token, sizeof(pair.token));
            erase(pair.command.code, sizeof(pair.command.code));
            queued = true;
            operationAt = nowMs();
            changed("cancelling", "none");
            erase(&cmd, sizeof(cmd));
            return true;
        }
        S2_PAIR_Clear(&pair);
        pair.command = cmd;
        terminal(true);
        erase(&cmd, sizeof(cmd));
        return true;
    }
    if (!S2_PAIR_Begin(&pair, &cmd, client, &crypto)) {
        erase(&cmd, sizeof(cmd));
        terminal(false);
        return true;
    }
    erase(&cmd, sizeof(cmd));
    queued = true;
    window = true;
    windowAt = nowMs();
    pollAt = windowAt;
    operationAt = windowAt;
    changed(pair.command.action == S2_PAIR_INSPECT   ? "inspecting"
            : pair.command.action == S2_PAIR_PREPARE ? "preparing"
            : pair.command.action == S2_PAIR_PAIR    ? "pairing"
                                                     : "unpairing",
            "none");
    if (pair.command.action == S2_PAIR_UNPAIR) {
        const S2_CONNECTION_VALUES *ep;
        S2_SESSION_TOKENS tokens;
        S2_CONNECTION_EnsureLoaded();
        ep = S2_CONNECTION_Current();
        if (!ep) {
            bool ok = S2_CONNECTION_Unpaired();
            if (!ok)
                pair.error = S2_PAIR_STORAGE;
            terminal(ok);
            return true;
        }
        unpairLegacy = ep->trustMode == 0;
        if (!S2_CONNECTION_PrepareTokens() ||
            S2_TOKEN_STORE_Load((S2_TOKEN_STORE *)S2_CONNECTION_Tokens(), &tokens) !=
                S2_TOKEN_STORE_OK ||
            !tokens.count) {
            erase(&tokens, sizeof(tokens));
            pair.error = S2_PAIR_UNPAIR_FAILED;
            terminal(false);
            return true;
        }
        S2_CONNECTION_UUID(ep->client, pair.client);
        S2_CONNECTION_UUID(ep->server, pair.remote);
        strcpy(pair.sessionHost, ep->host);
        pair.sessionPort = ep->port;
        pair.command.wan = ep->trustMode == 2;
        pair.command.ipv4 = ep->ipv4;
        {
            char base[48];
            strcpy(base, ep->path);
            size_t n = strlen(base);
            if (n < 2 || strcmp(base + n - 2, "v1")) {
                erase(&tokens, sizeof(tokens));
                pair.error = S2_PAIR_PROTOCOL;
                terminal(false);
                return true;
            }
            base[n - 2] = 0;
            snprintf(pair.sessionBase, sizeof(pair.sessionBase), "https://%s:%u%s", ep->host,
                     ep->port, base);
        }
        memcpy(pair.sessionRoot, ep->ca, 32);
        strcpy(pair.accessToken, tokens.token[tokens.count - 1]);
        erase(&tokens, sizeof(tokens));
        pair.step = S2_PAIR_UNPAIR_VERSIONS;
    }
    return true;
}
static bool sessionTarget(void) {
    return pair.step == S2_PAIR_SESSION_VERSIONS || pair.step == S2_PAIR_UNPAIR_VERSIONS ||
           pair.step == S2_PAIR_UNPAIRING;
}
void APP_S2_PAIRING_Tasks(void) {
    uint32_t now = nowMs();
    bool session = sessionTarget();
    S2_SESSION_REQUEST request;
    if (!queued && !active)
        return;
    if (TCPIP_SNTP_UTCSecondsGet() >= receipt.expires) {
        pair.error = pair.finalizeSent ? S2_PAIR_UNCERTAIN : S2_PAIR_TIMEOUT;
        terminal(false);
        return;
    }
    if (!NETWORK_MANAGER_IsReady() || !S2_TLS_ClockReady()) {
        if ((uint32_t)(now - operationAt) > 30000) {
            pair.error = S2_PAIR_NETWORK;
            terminal(false);
        }
        return;
    }
    if (queued) {
        queued = false;
        active = true;
        S2_TLS_Initialize(&work->httpsTls, NULL, noText);
    }
    S2_PAIR_Tasks(&pair, now);
    if (pair.step == S2_PAIR_FAILED) {
        terminal(false);
        return;
    }
    if (pair.step == S2_PAIR_COMPLETE) {
        bool ok = true;
        if (receipt.action == S2_PAIR_PAIR)
            ok = S2_CONNECTION_AdoptPair(
                receipt.request, pair.sessionHost, pair.sessionPort, pair.sessionPath,
                !strcmp(pair.sessionHost, pair.command.host) ? pair.command.ipv4 : 0, pair.client,
                pair.remote, pair.accessToken, pair.command.wan, pair.sessionRoot, pair.root,
                pair.command.url);
        if (receipt.action == S2_PAIR_UNPAIR)
            ok = S2_CONNECTION_Unpaired();
        if (!ok)
            pair.error = S2_PAIR_STORAGE;
        terminal(ok);
        return;
    }
    switch (ioState) {
    case IDLE: {
        const char *host = session ? pair.sessionHost : pair.command.host;
        uint16_t port = session ? pair.sessionPort : pair.command.port;
        if (work->httpsTls.state == S2_TLS_VERIFIED && !strcmp(work->httpsTls.hostname, host) &&
            targetPort == port &&
            (!session || pair.command.wan ||
             !memcmp(work->httpsTls.rootFingerprint, pair.sessionRoot, 32))) {
            ioState = TLS_WAIT;
            break;
        }
        closeTransport();
        strcpy(targetHost, host);
        targetPort = port;
        targetIp = (session && strcmp(host, pair.command.host) && receipt.action != S2_PAIR_UNPAIR)
                       ? 0
                       : pair.command.ipv4;
        phaseAt = now;
        if (!targetIp && TCPIP_DNS_Resolve(targetHost, TCPIP_DNS_TYPE_A) < 0) {
            pair.error = S2_PAIR_NETWORK;
            terminal(false);
            break;
        }
        ioState = RESOLVE;
        break;
    }
    case RESOLVE: {
        if (!targetIp) {
            IP_MULTI_ADDRESS ip;
            TCPIP_DNS_RESULT d;
            memset(&ip, 0, sizeof(ip));
            d = TCPIP_DNS_IsResolved(targetHost, &ip, IP_ADDRESS_TYPE_IPV4);
            if (d == TCPIP_DNS_RES_PENDING) {
                if ((uint32_t)(now - phaseAt) < 10000)
                    break;
                pair.error = S2_PAIR_NETWORK;
                terminal(false);
                break;
            }
            if (d != TCPIP_DNS_RES_OK || !ip.v4Add.Val) {
                pair.error = S2_PAIR_NETWORK;
                terminal(false);
                break;
            }
            targetIp = ip.v4Add.Val;
        }
        const S2_CONNECTION_VALUES *legacy = unpairLegacy ? S2_CONNECTION_Current() : NULL;
        bool ok = legacy ? S2_TLS_Start(&work->httpsTls, targetIp, targetPort, targetHost,
                                        legacy->ca, legacy->caLength, now)
                  : pair.command.wan
                      ? S2_TLS_StartPublic(&work->httpsTls, targetIp, targetPort, targetHost, now)
                  : session ? S2_TLS_StartPinned(&work->httpsTls, targetIp, targetPort, targetHost,
                                                 pair.sessionRoot, now)
                  : pair.authenticated
                      ? S2_TLS_StartPinned(&work->httpsTls, targetIp, targetPort, targetHost,
                                           pair.root, now)
                      : S2_TLS_StartPairing(&work->httpsTls, targetIp, targetPort, targetHost, now);
        if (!ok) {
            pair.error = S2_PAIR_TLS;
            terminal(false);
            break;
        }
        ioState = TLS_WAIT;
        break;
    }
    case TLS_WAIT:
        S2_TLS_Tasks(&work->httpsTls, now);
        if (work->httpsTls.state == S2_TLS_FAILED) {
            pair.error = S2_PAIR_TLS;
            terminal(false);
            break;
        }
        if (work->httpsTls.state != S2_TLS_VERIFIED)
            break;
        if (!session && !S2_PAIR_SetPeer(&pair, work->httpsTls.leafFingerprint,
                                         work->httpsTls.rootFingerprint, pair.command.wan)) {
            terminal(false);
            break;
        }
        if (!session && pair.authenticated && !pair.command.wan &&
            !S2_TLS_AuthenticateRoot(&work->httpsTls, pair.root)) {
            pair.error = S2_PAIR_TLS;
            terminal(false);
            break;
        }
        if (!S2_PAIR_Request(&pair, &request, now) ||
            !S2_HTTPS_BeginRequest(&work->http, &work->httpsTls, targetPort, &request, now)) {
            erase(&request, sizeof(request));
            pair.error = S2_PAIR_PROTOCOL;
            terminal(false);
            break;
        }
        erase(&request, sizeof(request));
        ioState = EXCHANGE;
        break;
    case EXCHANGE:
        S2_TLS_Tasks(&work->httpsTls, now);
        S2_HTTPS_Tasks(&work->http, now);
        if (work->http.state == S2_HTTPS_FAILED) {
            pair.error = pair.finalizeSent                             ? S2_PAIR_UNCERTAIN
                         : work->http.error == S2_HTTPS_ERROR_LIMIT    ? S2_PAIR_LIMIT
                         : work->http.error == S2_HTTPS_ERROR_PROTOCOL ? S2_PAIR_PROTOCOL
                         : work->http.error == S2_HTTPS_ERROR_TLS      ? S2_PAIR_TLS
                                                                       : S2_PAIR_NETWORK;
            terminal(false);
            break;
        }
        if (work->http.state == S2_HTTPS_DONE) {
            if (cancelCleanup && pair.step == S2_PAIR_ABORTING) {
                if (work->http.httpStatus == 204)
                    pair.step = S2_PAIR_COMPLETE;
                else {
                    pair.step = S2_PAIR_FAILED;
                    pair.error = S2_PAIR_REMOTE;
                }
            } else
                S2_PAIR_Response(&pair, work->http.httpStatus, work->http.body,
                                 work->http.bodyLength, now);
            S2_HTTPS_Release(&work->http);
            ioState = IDLE;
        }
        break;
    }
}
bool APP_S2_PAIRING_PollDue(void) {
    uint32_t now = nowMs();
    if (window && (uint32_t)(now - windowAt) >= 300000)
        window = false;
    return window && (uint32_t)(now - pollAt) >= 5000;
}
void APP_S2_PAIRING_Polled(void) {
    pollAt = nowMs();
}
bool APP_S2_PAIRING_StatusPending(void) {
    return dirty && receipt.serial != 0;
}
void APP_S2_PAIRING_StatusAck(uint32_t r) {
    ackRevision = r;
    if (ackRevision == revision)
        dirty = false;
}
size_t APP_S2_PAIRING_Status(char *out, size_t cap, uint32_t *rev) {
    cJSON *j = cJSON_CreateObject(), *nodes = cJSON_CreateArray();
    char id[37];
    const S2_CONNECTION_VALUES *ep;
    bool ok;
    if (!j || !nodes) {
        cJSON_Delete(j);
        cJSON_Delete(nodes);
        return 0;
    }
    S2_CONNECTION_EnsureLoaded();
    ep = S2_CONNECTION_Current();
    S2_CONNECTION_UUID(receipt.request, id);
    cJSON_AddNumberToObject(j, "schema", 4);
    cJSON_AddStringToObject(j, "request_id", id);
    cJSON_AddNumberToObject(j, "serial", receipt.serial);
    cJSON_AddStringToObject(j, "state", state);
    cJSON_AddStringToObject(j, "error", error);
    cJSON_AddNumberToObject(j, "expires_at", receipt.expires);
    cJSON_AddBoolToObject(j, "paired", ep != NULL);
    cJSON_AddStringToObject(j, "network",
                            pair.command.action == S2_PAIR_CANCEL ||
                                    pair.command.action == S2_PAIR_UNPAIR || !pair.command.url[0]
                                ? ""
                            : pair.command.wan ? "WAN"
                                               : "LAN");
    cJSON_AddStringToObject(j, "pairing_url",
                            receipt.action == S2_PAIR_CANCEL || receipt.action == S2_PAIR_UNPAIR
                                ? ""
                                : pair.command.url);
    cJSON_AddItemToObject(j, "nodes", nodes);
    for (size_t i = 0; i < pair.nodeCount; i++) {
        cJSON *node = cJSON_CreateObject();
        if (!node) {
            cJSON_Delete(j);
            return 0;
        }
        cJSON_AddStringToObject(node, "id", pair.nodes[i].id);
        cJSON_AddStringToObject(node, "name", pair.nodes[i].name);
        cJSON_AddStringToObject(node, "role", "CEM");
        cJSON_AddItemToArray(nodes, node);
    }
    cJSON_AddStringToObject(j, "selected_node_id", pair.remote);
    cJSON_AddStringToObject(j, "session_api_url", !strcmp(state, "paired") ? pair.sessionBase : "");
    cJSON_AddStringToObject(j, "trust",
                            ep              ? (ep->trustMode == 2 ? "pki" : "pinned")
                            : pair.peerSeen ? "provisional"
                                            : "unpaired");
    ok = cap <= INT32_MAX && cJSON_PrintPreallocated(j, out, (int)cap, false);
    cJSON_Delete(j);
    if (!ok)
        return 0;
    *rev = revision;
    return strlen(out);
}
