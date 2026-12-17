#include "s2_pairing.h"
#include <stdio.h>
#include <string.h>
static void wipe(void *p, size_t n) {
    volatile uint8_t *b = p;
    while (n--)
        *b++ = 0;
}
void S2_PAIR_Clear(S2_PAIRING *p) {
    if (p)
        wipe(p, sizeof(*p));
}
static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static bool uuid(const char *s, uint8_t b[16]) {
    unsigned i = 0, k = 0, nz = 0;
    if (!s || strlen(s) != 36)
        return false;
    while (i < 36) {
        int a, c;
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i++] != '-')
                return false;
            continue;
        }
        a = hex(s[i++]);
        c = hex(s[i++]);
        if (a < 0 || c < 0)
            return false;
        b[k] = (uint8_t)(a * 16 + c);
        nz |= b[k++];
    }
    return nz != 0;
}
static const char *str(const cJSON *j, const char *key, size_t maximum) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, key);
    return cJSON_IsString(v) && v->valuestring && strlen(v->valuestring) <= maximum ? v->valuestring
                                                                                    : NULL;
}
static bool alnum(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
bool S2_PAIR_URL(const char *url, char host[64], uint16_t *port, char path[96], bool pairing) {
    const char *p, *start;
    size_t n, label = 0;
    unsigned v = 443;
    bool letter = false;
    if (!url || strlen(url) > S2_PAIR_URL_MAX || strncmp(url, "https://", 8))
        return false;
    p = url + 8;
    start = p;
    while (*p && *p != '/' && *p != ':') {
        char c = *p++;
        if (c == '.') {
            if (!label || p[-2] == '-')
                return false;
            label = 0;
        } else {
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') ||
                (!label && c == '-') || ++label > 63)
                return false;
            letter |= c >= 'a' && c <= 'z';
        }
    }
    n = (size_t)(p - start);
    if (!n || n > 63 || !label || p[-1] == '-' || !letter)
        return false;
    memcpy(host, start, n);
    host[n] = 0;
    if (*p == ':') {
        v = 0;
        p++;
        if (*p < '0' || *p > '9')
            return false;
        while (*p >= '0' && *p <= '9') {
            v = v * 10 + (unsigned)(*p++ - '0');
            if (v > 65535)
                return false;
        }
        if (!v)
            return false;
    }
    if (*p != '/')
        return false;
    n = strlen(p);
    if (!n || n > 95)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!(alnum(p[i]) || strchr("/-_.", p[i])))
            return false;
    if (strstr(p, "..") || strstr(p, "//"))
        return false;
    if (p[n - 1] != '/') {
        if (pairing || n == 95)
            return false;
        memcpy(path, p, n);
        path[n++] = '/';
        path[n] = 0;
    } else
        strcpy(path, p);
    if (pairing) {
        const char *last = path + n - 1;
        while (last > path && last[-1] != '/')
            last--;
        if (*last == 'v' && last[1] >= '0' && last[1] <= '9') {
            const char *q = last + 1;
            while (*q >= '0' && *q <= '9')
                q++;
            if (*q == '/')
                return false;
        }
    }
    *port = (uint16_t)v;
    return true;
}
static bool ip(const char *s, uint32_t *out) {
    unsigned a[4];
    const char *p = s;
    *out = 0;
    if (!s)
        return false;
    if (!*s)
        return true;
    for (unsigned i = 0; i < 4; i++) {
        unsigned v = 0, n = 0;
        if (*p == '0' && p[1] >= '0' && p[1] <= '9')
            return false;
        while (*p >= '0' && *p <= '9') {
            v = v * 10 + (unsigned)(*p++ - '0');
            if (++n > 3 || v > 255)
                return false;
        }
        if (!n)
            return false;
        a[i] = v;
        if (i < 3) {
            if (*p++ != '.')
                return false;
        } else if (*p)
            return false;
    }
    if (!a[0] || a[0] == 127 || a[0] >= 224 || (a[0] == 169 && a[1] == 254) || a[3] == 255)
        return false;
    *out = a[0] | a[1] << 8 | a[2] << 16 | a[3] << 24;
    return true;
}
static bool number(const cJSON *j, const char *key, uint32_t *out) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, key);
    if (!cJSON_IsNumber(v) || v->valuedouble < 0 || v->valuedouble > 4294967295.0 ||
        v->valuedouble != (uint32_t)v->valuedouble)
        return false;
    *out = (uint32_t)v->valuedouble;
    return true;
}
bool S2_PAIR_ParseCommand(const cJSON *j, uint32_t now, S2_PAIR_COMMAND *c) {
    static const char *keys[] = {"schema",  "request_id",  "serial",  "expires_at",
                                 "action",  "pairing_url", "network", "ipv4_override",
                                 "node_id", "pairing_code"};
    const cJSON *v;
    unsigned mask = 0, i;
    uint32_t schema;
    const char *s, *url, *net, *route, *node, *code;
    uint8_t id[16];
    char basePath[96];
    if (!j || !c || !cJSON_IsObject(j) || !now)
        return false;
    memset(c, 0, sizeof(*c));
    for (v = j->child; v; v = v->next) {
        for (i = 0; i < 10; i++)
            if (v->string && !strcmp(v->string, keys[i]))
                break;
        if (i == 10 || (mask & (1u << i)))
            return false;
        mask |= 1u << i;
    }
    if (mask != 1023)
        return false;
    if (!number(j, "schema", &schema) || schema != 4 || !number(j, "serial", &c->serial) ||
        !c->serial || !number(j, "expires_at", &c->expires) || c->expires <= now ||
        c->expires - now > 300 || !uuid(str(j, "request_id", 36), c->request))
        return false;
    s = str(j, "action", 8);
    if (!s)
        return false;
    c->action = !strcmp(s, "inspect")   ? S2_PAIR_INSPECT
                : !strcmp(s, "prepare") ? S2_PAIR_PREPARE
                : !strcmp(s, "pair")    ? S2_PAIR_PAIR
                : !strcmp(s, "cancel")  ? S2_PAIR_CANCEL
                : !strcmp(s, "unpair")  ? S2_PAIR_UNPAIR
                                        : S2_PAIR_NONE;
    url = str(j, "pairing_url", 191);
    net = str(j, "network", 3);
    route = str(j, "ipv4_override", 15);
    node = str(j, "node_id", 36);
    code = str(j, "pairing_code", 97);
    if (!c->action || !url || !net || !route || !node || !code)
        return false;
    if (c->action == S2_PAIR_CANCEL || c->action == S2_PAIR_UNPAIR)
        return !*url && !*net && !*route && !*node && !*code;
    if (!S2_PAIR_URL(url, c->host, &c->port, basePath, true) ||
        (strcmp(net, "LAN") && strcmp(net, "WAN")) || !ip(route, &c->ipv4) ||
        (*node && !uuid(node, id)))
        return false;
    c->wan = !strcmp(net, "WAN");
    strcpy(c->url, url);
    strcpy(c->node, node);
    if (c->action == S2_PAIR_PREPARE && !*node)
        return false;
    if (c->action != S2_PAIR_PAIR)
        return !*code;
    s = strchr(code, '-');
    size_t prefix = s ? (size_t)(s - code) : 0, token = s ? strlen(s + 1) : strlen(code);
    if ((s && (!prefix || prefix > 32 || strchr(s + 1, '-'))) || token < 4 || token > 64)
        return false;
    for (i = 0; code[i]; i++)
        if (code[i] != '-' && !alnum(code[i]))
            return false;
    strcpy(c->code, code);
    return true;
}
static int b64(char c) {
    const char *p;
    static const char h[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    p = strchr(h, c);
    return p && c ? (int)(p - h) : -1;
}
static bool decode64(const char *s, uint8_t *out, size_t cap, size_t *length) {
    size_t i, k = 0, n = s ? strlen(s) : 0;
    if (!n || n % 4 || n > 4 * ((cap + 2) / 3))
        return false;
    for (i = 0; i < n; i += 4) {
        int a = b64(s[i]), b = b64(s[i + 1]), c = s[i + 2] == '=' ? 0 : b64(s[i + 2]),
            d = s[i + 3] == '=' ? 0 : b64(s[i + 3]);
        uint32_t v;
        if (a < 0 || b < 0 || c < 0 || d < 0 ||
            (s[i + 2] == '=' && (s[i + 3] != '=' || (b & 15))) ||
            (s[i + 3] == '=' && s[i + 2] != '=' && (c & 3)) ||
            ((s[i + 2] == '=' || s[i + 3] == '=') && i + 4 != n))
            return false;
        v = (uint32_t)a << 18 | (uint32_t)b << 12 | (uint32_t)c << 6 | (uint32_t)d;
        if (k >= cap)
            return false;
        out[k++] = (uint8_t)(v >> 16);
        if (s[i + 2] != '=') {
            if (k >= cap)
                return false;
            out[k++] = (uint8_t)(v >> 8);
        }
        if (s[i + 3] != '=') {
            if (k >= cap)
                return false;
            out[k++] = (uint8_t)v;
        }
    }
    *length = k;
    return true;
}
static bool utf8(const uint8_t *data, size_t length) {
    size_t i = 0;
    while (i < length) {
        unsigned ch = data[i++], count, minimum, code, k;
        if (ch < 0x80)
            continue;
        if (ch >= 0xc2 && ch <= 0xdf) {
            count = 1;
            minimum = 0x80;
            code = ch & 31;
        } else if (ch >= 0xe0 && ch <= 0xef) {
            count = 2;
            minimum = 0x800;
            code = ch & 15;
        } else if (ch >= 0xf0 && ch <= 0xf4) {
            count = 3;
            minimum = 0x10000;
            code = ch & 7;
        } else
            return false;
        if (length - i < count)
            return false;
        for (k = 0; k < count; k++) {
            ch = data[i++];
            if ((ch & 0xc0) != 0x80)
                return false;
            code = (code << 6) | (ch & 63);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            return false;
    }
    return true;
}
static bool unique(const cJSON *j) {
    const cJSON *a, *b;
    for (a = j->child; a; a = a->next) {
        if (cJSON_IsObject(j))
            for (b = a->next; b; b = b->next)
                if (a->string && b->string && !strcmp(a->string, b->string))
                    return false;
        if (!unique(a))
            return false;
    }
    return true;
}
static cJSON *parse(const char *s, size_t n) {
    size_t depth = 0, tokens = 0;
    bool quoted = false, escape = false;
    const char *end;
    cJSON *j;
    if (!s || !n || n > S2_SESSION_JSON_MAX || memchr(s, 0, n) || !utf8((const uint8_t *)s, n))
        return NULL;
    for (size_t i = 0; i < n; i++) {
        unsigned ch = (unsigned char)s[i];
        if (quoted) {
            if (ch < 32)
                return NULL;
            if (escape) {
                if (ch == 'u' && i + 4 < n && !memcmp(s + i + 1, "0000", 4))
                    return NULL;
                escape = false;
            } else if (ch == '\\')
                escape = true;
            else if (ch == '"')
                quoted = false;
        } else if (ch == '"') {
            quoted = true;
            if (++tokens > 256)
                return NULL;
        } else if (ch == '{' || ch == '[') {
            if (++depth > 12)
                return NULL;
        } else if (ch == '}' || ch == ']') {
            if (!depth)
                return NULL;
            depth--;
        }
    }
    if (quoted || depth)
        return NULL;
    j = cJSON_ParseWithLengthOpts(s, n, &end, false);
    if (!j)
        return NULL;
    while (end < s + n && strchr(" \r\n\t", *end))
        end++;
    if (end != s + n || !unique(j)) {
        cJSON_Delete(j);
        return NULL;
    }
    return j;
}
void S2_PAIR_Fail(S2_PAIRING *p, S2_PAIR_ERROR error) {
    if (!p)
        return;
    p->error = error;
    wipe(p->token, sizeof(p->token));
    wipe(p->command.code, sizeof(p->command.code));
    wipe(p->challenge, sizeof(p->challenge));
    wipe(p->response, sizeof(p->response));
    p->sent = false;
    p->step = p->attempt[0] && !p->finalizeSent ? S2_PAIR_ABORTING : S2_PAIR_FAILED;
}
bool S2_PAIR_Begin(S2_PAIRING *p, const S2_PAIR_COMMAND *c, const char client[37],
                   const S2_PAIR_CRYPTO *crypto) {
    uint8_t id[16];
    const char *dash;
    if (!p || !c || !crypto || !crypto->random || !crypto->hmac || !uuid(client, id))
        return false;
    S2_PAIR_Clear(p);
    p->command = *c;
    p->crypto = *crypto;
    strcpy(p->client, client);
    strcpy(p->remote, c->node);
    p->step = S2_PAIR_VERSIONS;
    if (c->action == S2_PAIR_PAIR) {
        dash = strchr(c->code, '-');
        if (dash) {
            memcpy(p->alias, c->code, (size_t)(dash - c->code));
            strcpy(p->token, dash + 1);
        } else
            strcpy(p->token, c->code);
        wipe(p->command.code, sizeof(p->command.code));
        if (!crypto->random(crypto->user, p->challenge, 32)) {
            S2_PAIR_Fail(p, S2_PAIR_STORAGE);
            return false;
        }
    }
    return true;
}
bool S2_PAIR_SetPeer(S2_PAIRING *p, const uint8_t leaf[32], const uint8_t root[32],
                     bool publicVerified) {
    if (!p || !leaf || !root || (p->command.wan && !publicVerified))
        return false;
    if (p->peerSeen && !p->command.wan && memcmp(p->leaf, leaf, 32)) {
        S2_PAIR_Fail(p, S2_PAIR_CERTIFICATE_CHANGED);
        return false;
    }
    memcpy(p->leaf, leaf, 32);
    memcpy(p->root, root, 32);
    p->peerSeen = true;
    return true;
}
static bool version(const cJSON *j) {
    const cJSON *v;
    if (!cJSON_IsArray(j))
        return false;
    cJSON_ArrayForEach(v, j) if (cJSON_IsString(v) && !strcmp(v->valuestring, "v1")) return true;
    return false;
}
static bool requestUrl(char out[640], const char *base, const char *suffix) {
    int n = snprintf(out, 640, "%s%s", base, suffix);
    return n > 0 && n < 640;
}
bool S2_PAIR_Request(S2_PAIRING *p, S2_SESSION_REQUEST *q, uint32_t now) {
    char nonce[45], reply[45], target[96] = "";
    int n;
    const char *suffix = "";
    if (!p || !q || p->sent)
        return false;
    memset(q, 0, sizeof(*q));
    q->method = "POST";
    switch (p->step) {
    case S2_PAIR_VERSIONS:
        q->method = "GET";
        break;
    case S2_PAIR_ENDPOINT:
        q->method = "GET";
        suffix = "v1/endpoint";
        break;
    case S2_PAIR_NODES:
        q->method = "GET";
        suffix = "v1/nodes";
        break;
    case S2_PAIR_PREPARING:
        suffix = "v1/preparePairing";
        n = snprintf(q->body, sizeof(q->body),
                     "{\"clientNodeDescription\":{\"id\":\"%s\",\"brand\":\"Tulip\",\"type\":"
                     "\"heatpump\",\"modelName\":\"Connect "
                     "V2\",\"role\":\"RM\"},\"clientEndpointDescription\":{\"name\":\"Tulip "
                     "Connect\",\"deployment\":\"LAN\"},\"serverNodeId\":\"%s\"}",
                     p->client, p->remote);
        if (n < 0 || (size_t)n >= sizeof(q->body))
            return false;
        break;
    case S2_PAIR_REQUESTING:
        suffix = "v1/requestPairing";
        S2_CONNECTION_Base64(p->challenge, 32, nonce);
        if (p->remote[0])
            snprintf(target, sizeof(target), ",\"nodeId\":\"%s\"", p->remote);
        else if (p->alias[0])
            snprintf(target, sizeof(target), ",\"nodeIdAlias\":\"%s\"", p->alias);
        n = snprintf(
            q->body, sizeof(q->body),
            "{\"clientNodeDescription\":{\"id\":\"%s\",\"brand\":\"Tulip\",\"type\":\"heatpump\","
            "\"modelName\":\"Connect "
            "V2\",\"role\":\"RM\"},\"clientEndpointDescription\":{\"name\":\"Tulip "
            "Connect\",\"deployment\":\"LAN\"},\"supportedCommunicationProtocols\":[\"WebSocket\"],"
            "\"supportedS2MessageVersions\":[\"v1.0.0\"],\"supportedHmacHashingAlgorithms\":["
            "\"SHA256\"],\"clientHmacChallenge\":\"%s\",\"forcePairing\":false%s}",
            p->client, nonce, target);
        if (n < 0 || (size_t)n >= sizeof(q->body))
            return false;
        p->started = now;
        p->attemptStarted = true;
        break;
    case S2_PAIR_DETAILS:
        suffix = "v1/requestConnectionDetails";
        strcpy(q->bearer, p->attempt);
        S2_CONNECTION_Base64(p->response, 32, reply);
        snprintf(q->body, sizeof(q->body), "{\"serverHmacChallengeResponse\":\"%s\"}", reply);
        break;
    case S2_PAIR_SESSION_VERSIONS:
        q->method = "GET";
        if (!requestUrl(q->url, p->sessionBase, ""))
            return false;
        p->sent = true;
        return true;
    case S2_PAIR_FINALIZING:
    case S2_PAIR_ABORTING:
        suffix = "v1/finalizePairing";
        strcpy(q->bearer, p->attempt);
        strcpy(q->body,
               p->step == S2_PAIR_FINALIZING ? "{\"success\":true}" : "{\"success\":false}");
        p->finalizeSent = p->step == S2_PAIR_FINALIZING;
        break;
    case S2_PAIR_CANCELLING:
        suffix = "v1/cancelPreparePairing";
        snprintf(q->body, sizeof(q->body), "{\"clientNodeId\":\"%s\",\"serverNodeId\":\"%s\"}",
                 p->client, p->remote);
        break;
    case S2_PAIR_UNPAIR_VERSIONS:
        q->method = "GET";
        if (!requestUrl(q->url, p->sessionBase, ""))
            return false;
        p->sent = true;
        return true;
    case S2_PAIR_UNPAIRING:
        if (!requestUrl(q->url, p->sessionBase, "v1/unpair"))
            return false;
        strcpy(q->bearer, p->accessToken);
        snprintf(q->body, sizeof(q->body), "{\"clientNodeId\":\"%s\",\"serverNodeId\":\"%s\"}",
                 p->client, p->remote);
        p->sent = true;
        return true;
    default:
        return false;
    }
    if (!requestUrl(q->url, p->command.url, suffix))
        return false;
    p->sent = true;
    return true;
}
static bool hmac(S2_PAIRING *p, const uint8_t *key, size_t n, uint8_t out[32]) {
    uint8_t message[128];
    size_t len = strlen(p->token), tail = p->command.wan ? strlen(p->command.host) : 32;
    memcpy(message, p->token, len);
    memcpy(message + len, p->command.wan ? (const void *)p->command.host : p->leaf, tail);
    bool ok = p->crypto.hmac(key, n, message, len + tail, out);
    wipe(message, sizeof(message));
    return ok;
}
bool S2_PAIR_Response(S2_PAIRING *p, unsigned status, const char *body, size_t length,
                      uint32_t now) {
    cJSON *j = NULL;
    const cJSON *v, *desc;
    const char *s;
    uint8_t bytes[192], expected[32], id[16];
    size_t n;
    bool ok = false;
    if (!p || !p->sent)
        return false;
    p->sent = false;
    S2_PAIR_Tasks(p, now);
    if (p->step == S2_PAIR_FAILED)
        return false;
    if (p->step == S2_PAIR_ABORTING) {
        p->step = S2_PAIR_FAILED;
        wipe(p->attempt, sizeof(p->attempt));
        return false;
    }
    if (p->step == S2_PAIR_PREPARING || p->step == S2_PAIR_CANCELLING ||
        p->step == S2_PAIR_FINALIZING || p->step == S2_PAIR_UNPAIRING) {
        if (status != 204) {
            S2_PAIR_Fail(p, p->finalizeSent                ? S2_PAIR_UNCERTAIN
                            : p->step == S2_PAIR_UNPAIRING ? S2_PAIR_UNPAIR_FAILED
                                                           : S2_PAIR_REMOTE);
            return false;
        }
        p->step = S2_PAIR_COMPLETE;
        wipe(p->attempt, sizeof(p->attempt));
        return true;
    }
    if (status != 200) {
        S2_PAIR_Fail(p, status == 400   ? S2_PAIR_INCOMPATIBLE
                        : status == 403 ? S2_PAIR_INVALID_CODE
                                        : S2_PAIR_REMOTE);
        return false;
    }
    j = parse(body, length);
    if (!j) {
        S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
        return false;
    }
    switch (p->step) {
    case S2_PAIR_VERSIONS:
        if (!version(j)) {
            S2_PAIR_Fail(p, S2_PAIR_API_VERSION);
            break;
        }
        p->step = p->command.action == S2_PAIR_PAIR ? S2_PAIR_REQUESTING
                  : p->command.action == S2_PAIR_PREPARE
                      ? (p->command.wan ? S2_PAIR_COMPLETE : S2_PAIR_PREPARING)
                  : p->command.wan ? S2_PAIR_COMPLETE
                                   : S2_PAIR_ENDPOINT;
        ok = true;
        break;
    case S2_PAIR_ENDPOINT:
        s = str(j, "deployment", 3);
        if (!s || strcmp(s, "LAN")) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        p->step = S2_PAIR_NODES;
        ok = true;
        break;
    case S2_PAIR_NODES:
        if (!cJSON_IsArray(j)) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        cJSON_ArrayForEach(v, j) {
            s = str(v, "role", 3);
            if (!s || strcmp(s, "CEM"))
                continue;
            if (p->nodeCount == 4) {
                S2_PAIR_Fail(p, S2_PAIR_LIMIT);
                goto done;
            }
            s = str(v, "id", 36);
            if (!uuid(s, id)) {
                S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
                goto done;
            }
            strcpy(p->nodes[p->nodeCount].id, s);
            s = str(v, "userDefinedName", 64);
            if (!s)
                s = str(v, "modelName", 64);
            if (!s)
                s = str(v, "brand", 64);
            if (!s) {
                S2_PAIR_Fail(p, S2_PAIR_LIMIT);
                goto done;
            }
            for (size_t i = 0; s[i]; i++)
                if ((unsigned char)s[i] < 32) {
                    S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
                    goto done;
                }
            strcpy(p->nodes[p->nodeCount++].name, s);
        }
        if (!p->nodeCount) {
            S2_PAIR_Fail(p, S2_PAIR_NO_NODE);
            break;
        }
        p->step = S2_PAIR_COMPLETE;
        ok = true;
        break;
    case S2_PAIR_REQUESTING:
        if (!cJSON_IsObject(j)) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        s = str(j, "pairingAttemptId", 256);
        if (!s || strlen(s) < 32) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        for (size_t i = 0; s[i]; i++)
            if ((unsigned char)s[i] < 33 || (unsigned char)s[i] > 126) {
                S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
                goto done;
            }
        strcpy(p->attempt, s);
        desc = cJSON_GetObjectItemCaseSensitive(j, "serverNodeDescription");
        s = str(desc, "role", 3);
        if (!s || strcmp(s, "CEM")) {
            S2_PAIR_Fail(p, S2_PAIR_WRONG_ROLE);
            break;
        }
        s = str(desc, "id", 36);
        if (!uuid(s, id) || (p->remote[0] && strcmp(s, p->remote))) {
            S2_PAIR_Fail(p, S2_PAIR_NO_NODE);
            break;
        }
        strcpy(p->remote, s);
        desc = cJSON_GetObjectItemCaseSensitive(j, "serverEndpointDescription");
        s = str(desc, "deployment", 3);
        if (!s || strcmp(s, p->command.wan ? "WAN" : "LAN")) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        s = str(j, "selectedHmacHashingAlgorithm", 16);
        if (!s || strcmp(s, "SHA256") ||
            !decode64(str(j, "clientHmacChallengeResponse", 44), bytes, 32, &n) || n != 32 ||
            !hmac(p, p->challenge, 32, expected)) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        {
            unsigned diff = 0;
            for (size_t i = 0; i < 32; i++)
                diff |= bytes[i] ^ expected[i];
            if (diff) {
                S2_PAIR_Fail(p, S2_PAIR_INVALID_CODE);
                break;
            }
        }
        if (!decode64(str(j, "serverHmacChallenge", 172), bytes, 128, &n) || n < 32 ||
            !hmac(p, bytes, n, p->response)) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        p->authenticated = true;
        memcpy(p->sessionRoot, p->root, 32);
        wipe(p->token, sizeof(p->token));
        wipe(p->challenge, sizeof(p->challenge));
        p->step = S2_PAIR_DETAILS;
        ok = true;
        break;
    case S2_PAIR_DETAILS:
        s = str(j, "accessToken", 256);
        if (!decode64(s, bytes, sizeof(bytes), &n) || n < 32) {
            S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
            break;
        }
        strcpy(p->accessToken, s);
        s = str(j, "initiateSessionUrl", 191);
        {
            char path[96];
            if (!S2_PAIR_URL(s, p->sessionHost, &p->sessionPort, path, false) ||
                strlen(path) + 2 > 47) {
                S2_PAIR_Fail(p, S2_PAIR_LIMIT);
                break;
            }
            snprintf(p->sessionBase, sizeof(p->sessionBase), "https://%s:%u%s", p->sessionHost,
                     p->sessionPort, path);
            strcpy(p->sessionPath, path);
            strcat(p->sessionPath, "v1");
        }
        desc = cJSON_GetObjectItemCaseSensitive(j, "certificateFingerprint");
        if (!p->command.wan && desc) {
            s = str(desc, "SHA256", 95);
            if (!s) {
                S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
                break;
            }
            unsigned k = 0;
            for (size_t i = 0; s[i];) {
                if (s[i] == ':') {
                    i++;
                    continue;
                }
                char ac = s[i++];
                int a = hex(ac >= 'A' && ac <= 'F' ? ac + 32 : ac);
                if (!s[i]) {
                    k = 99;
                    break;
                }
                char bc = s[i++];
                int b = hex(bc >= 'A' && bc <= 'F' ? bc + 32 : bc);
                if (a < 0 || b < 0 || k >= 32) {
                    k = 99;
                    break;
                }
                p->sessionRoot[k++] = (uint8_t)(a * 16 + b);
            }
            if (k != 32) {
                S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
                break;
            }
        }
        p->step = S2_PAIR_SESSION_VERSIONS;
        ok = true;
        break;
    case S2_PAIR_SESSION_VERSIONS:
        if (!version(j)) {
            S2_PAIR_Fail(p, S2_PAIR_API_VERSION);
            break;
        }
        p->step = S2_PAIR_FINALIZING;
        ok = true;
        break;
    case S2_PAIR_UNPAIR_VERSIONS:
        if (!version(j)) {
            S2_PAIR_Fail(p, S2_PAIR_API_VERSION);
            break;
        }
        p->step = S2_PAIR_UNPAIRING;
        ok = true;
        break;
    default:
        S2_PAIR_Fail(p, S2_PAIR_PROTOCOL);
        break;
    }
done:
    if (j)
        cJSON_Delete(j);
    wipe(bytes, sizeof(bytes));
    wipe(expected, sizeof(expected));
    return ok;
}
void S2_PAIR_Tasks(S2_PAIRING *p, uint32_t now) {
    if (!p)
        return;
    if (p->command.action == S2_PAIR_PAIR && p->attemptStarted &&
        (uint32_t)(now - p->started) >= 15000u && p->step != S2_PAIR_COMPLETE &&
        p->step != S2_PAIR_FAILED) {
        p->error = p->finalizeSent ? S2_PAIR_UNCERTAIN : S2_PAIR_TIMEOUT;
        p->step = S2_PAIR_FAILED;
        p->sent = false;
        wipe(p->token, sizeof(p->token));
        wipe(p->command.code, sizeof(p->command.code));
    }
}
