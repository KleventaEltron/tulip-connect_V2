#include "s2_connection.h"
#include <stdio.h>
#include <string.h>
#define O(name) SEEP_OFFSET_S2_CONNECTION_##name
static void erase(void *p, size_t n) {
    volatile uint8_t *b = p;
    while (n--)
        *b++ = 0;
}
static uint16_t u16(const uint8_t *p) {
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}
static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void w16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void w32(uint8_t *p, uint32_t v) {
    unsigned i;
    for (i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}
static uint32_t crc(const uint8_t *p, size_t n) {
    uint32_t v = ~0u;
    unsigned j;
    while (n--) {
        v ^= *p++;
        for (j = 0; j < 8; j++)
            v = (v >> 1) ^ ((0u - (v & 1u)) & 0xedb88320u);
    }
    return ~v;
}
static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static bool uuid(const char *s, uint8_t out[16]) {
    size_t i, j = 0;
    unsigned nonzero = 0;
    if (!s || strlen(s) != 36)
        return false;
    for (i = 0; i < 36;) {
        int a, b;
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i++] != '-')
                return false;
            continue;
        }
        a = hex(s[i++]);
        b = hex(s[i++]);
        if (a < 0 || b < 0)
            return false;
        out[j] = (uint8_t)(a * 16 + b);
        nonzero |= out[j++];
    }
    return nonzero != 0;
}
void S2_CONNECTION_UUID(const uint8_t b[16], char out[37]) {
    static const char h[] = "0123456789abcdef";
    unsigned i, k = 0;
    for (i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            out[k++] = '-';
        out[k++] = h[b[i] >> 4];
        out[k++] = h[b[i] & 15];
    }
    out[k] = 0;
}
void S2_CONNECTION_Base64(const uint8_t *p, size_t n, char *out) {
    static const char h[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i, k = 0;
    for (i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)p[i] << 16;
        if (i + 1 < n)
            v |= (uint32_t)p[i + 1] << 8;
        if (i + 2 < n)
            v |= p[i + 2];
        out[k++] = h[v >> 18];
        out[k++] = h[(v >> 12) & 63];
        out[k++] = i + 1 < n ? h[(v >> 6) & 63] : '=';
        out[k++] = i + 2 < n ? h[v & 63] : '=';
    }
    out[k] = 0;
}
static int b64(char c) {
    const char *p;
    static const char h[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    p = strchr(h, c);
    return p && c ? (int)(p - h) : -1;
}
static bool decode64(const char *s, uint8_t *out, size_t capacity, size_t *length) {
    size_t i, k = 0, n;
    if (!s || (n = strlen(s)) == 0 || n % 4 || n > 4 * ((capacity + 2) / 3))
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
        if (k >= capacity)
            return false;
        out[k++] = (uint8_t)(v >> 16);
        if (s[i + 2] != '=') {
            if (k >= capacity)
                return false;
            out[k++] = (uint8_t)(v >> 8);
        }
        if (s[i + 3] != '=') {
            if (k >= capacity)
                return false;
            out[k++] = (uint8_t)v;
        }
    }
    *length = k;
    return true;
}
static bool host(const char *s) {
    size_t i, n = s ? strlen(s) : 0, label = 0;
    bool letter = false;
    if (!n || n > 63)
        return false;
    for (i = 0; i < n; i++) {
        char c = s[i];
        if (c == '.') {
            if (!label || s[i - 1] == '-')
                return false;
            label = 0;
        } else {
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') ||
                (!label && c == '-') || ++label > 63)
                return false;
            letter |= c >= 'a' && c <= 'z';
        }
    }
    return label && s[n - 1] != '-' && letter;
}
static bool path(const char *s) {
    size_t i, n = s ? strlen(s) : 0;
    if (n < 3 || n > 47 || s[0] != '/' || strcmp(s + n - 3, "/v1") || strstr(s, "..") ||
        strstr(s, "//"))
        return false;
    for (i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              strchr("/-_.", c)))
            return false;
    }
    return true;
}
static bool ip(const char *s, uint32_t *value) {
    unsigned a[4], i;
    const char *p = s;
    *value = 0;
    if (!s)
        return false;
    if (!*s)
        return true;
    for (i = 0; i < 4; i++) {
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
    *value = a[0] | a[1] << 8 | a[2] << 16 | a[3] << 24;
    return true;
}
bool S2_CONNECTION_PublicDigest(const S2_CONNECTION_CRYPTO *crypto, const S2_CONNECTION_VALUES *v,
                                uint8_t out[32]) {
    char text[900], ca[601], client[37], server[37], route[16] = "";
    int n;
    S2_CONNECTION_Base64(v->ca, v->caLength, ca);
    S2_CONNECTION_UUID(v->client, client);
    S2_CONNECTION_UUID(v->server, server);
    if (v->ipv4)
        snprintf(route, sizeof(route), "%u.%u.%u.%u", (unsigned)(v->ipv4 & 255),
                 (unsigned)((v->ipv4 >> 8) & 255), (unsigned)((v->ipv4 >> 16) & 255),
                 (unsigned)(v->ipv4 >> 24));
    n = snprintf(text, sizeof(text), "s2-connection-v1\n%s\n%u\n%s\n%s\n%s\n%s\n%s\n", v->host,
                 v->port, v->path, route, client, server, ca);
    return n > 0 && (size_t)n < sizeof(text) && crypto->hash(text, (size_t)n, out);
}
static const char *string(const cJSON *j, const char *key, size_t maximum) {
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(j, key);
    return cJSON_IsString(c) && c->valuestring && strlen(c->valuestring) <= maximum ? c->valuestring
                                                                                    : NULL;
}
bool S2_CONNECTION_Parse(const cJSON *j, const S2_CONNECTION_CRYPTO *crypto,
                         S2_CONNECTION_VALUES *v) {
    static const char *keys[] = {"schema",         "request_id",     "host",
                                 "port",           "api_path",       "ipv4_override",
                                 "client_node_id", "server_node_id", "initial_access_token",
                                 "ca_der_base64",  "reset_pairing"};
    const cJSON *c, *b;
    unsigned mask = 0, i;
    size_t n;
    const char *s;
    if (!j || !v || !crypto || !crypto->hash || !crypto->trust || !cJSON_IsObject(j))
        return false;
    memset(v, 0, sizeof(*v));
    for (c = j->child; c; c = c->next) {
        for (i = 0; i < 11; i++)
            if (c->string && !strcmp(c->string, keys[i]))
                break;
        if (i == 11 || (mask & (1u << i)))
            goto bad;
        mask |= 1u << i;
    }
    if (mask != 2047u)
        goto bad;
    c = cJSON_GetObjectItemCaseSensitive(j, "schema");
    if (!cJSON_IsNumber(c) || c->valuedouble != 1)
        goto bad;
    c = cJSON_GetObjectItemCaseSensitive(j, "port");
    if (!cJSON_IsNumber(c) || c->valuedouble < 1 || c->valuedouble > 65535 ||
        c->valuedouble != (uint16_t)c->valuedouble)
        goto bad;
    v->port = (uint16_t)c->valuedouble;
    b = cJSON_GetObjectItemCaseSensitive(j, "reset_pairing");
    if (!cJSON_IsBool(b))
        goto bad;
    v->reset = cJSON_IsTrue(b);
    if (!uuid(string(j, "request_id", 36), v->request) ||
        !uuid(string(j, "client_node_id", 36), v->client) ||
        !uuid(string(j, "server_node_id", 36), v->server))
        goto bad;
    s = string(j, "host", 63);
    if (!host(s))
        goto bad;
    strcpy(v->host, s);
    s = string(j, "api_path", 47);
    if (!path(s))
        goto bad;
    strcpy(v->path, s);
    if (!ip(string(j, "ipv4_override", 15), &v->ipv4) ||
        !decode64(string(j, "initial_access_token", 44), v->bootstrap, 32, &n) || n != 32)
        goto bad;
    if (!decode64(string(j, "ca_der_base64", 600), v->ca, sizeof(v->ca), &n) || n < 64)
        goto bad;
    v->caLength = (uint16_t)n;
    if (!crypto->trust(v->ca, n) || !S2_CONNECTION_PublicDigest(crypto, v, v->digest))
        goto bad;
    return true;
bad:
    erase(v, sizeof(*v));
    return false;
}
static bool same(const S2_CONNECTION_VALUES *a, const S2_CONNECTION_VALUES *b) {
    return !memcmp(a->digest, b->digest, 32) && !memcmp(a->bootstrap, b->bootstrap, 32);
}
static void encode(uint8_t *b, const S2_CONNECTION_VALUES *v, uint32_t generation) {
    memset(b, 0, S2_CONNECTION_RECORD_SIZE);
    w16(b + O(SCHEMA), v->trustMode == 255 ? 0x5345 : v->trustMode ? 0x5344 : 0x5343);
    w16(b + O(CA_LENGTH), v->caLength);
    w16(b + O(PORT), v->port);
    b[O(HOST_LENGTH)] = (uint8_t)strlen(v->host);
    b[O(PATH_LENGTH)] = (uint8_t)strlen(v->path);
    w32(b + O(IPV4), v->ipv4);
    w32(b + O(GENERATION), generation);
    memcpy(b + O(REQUEST_ID), v->request, 16);
    memcpy(b + O(HOST), v->host, 64);
    memcpy(b + O(PATH), v->path, 48);
    memcpy(b + O(CLIENT_ID), v->client, 16);
    memcpy(b + O(SERVER_ID), v->server, 16);
    memcpy(b + O(BOOTSTRAP), v->bootstrap, 32);
    memcpy(b + O(CA), v->ca, v->caLength);
    memcpy(b + O(PUBLIC_SHA256), v->digest, 32);
    memcpy(b + O(PAIRING_EPOCH), v->epoch, 16);
    b[O(RESET)] = v->reset;
    b[O(SEEDED)] = v->seeded;
    b[O(TRUST_MODE)] = v->trustMode == 255 ? 0 : v->trustMode;
    w32(b + O(CRC32), crc(b, O(CRC32)));
    w32(b + O(COMMIT), 0x5343434du);
}
static bool decode(const uint8_t *b, const S2_CONNECTION_CRYPTO *crypto, S2_CONNECTION_VALUES *v) {
    uint8_t check[32];
    uint16_t n = u16(b + O(CA_LENGTH));
    if (u16(b + O(SCHEMA)) == 0x5345 && u32(b + O(COMMIT)) == 0x5343434du &&
        u32(b + O(CRC32)) == crc(b, O(CRC32))) {
        memset(v, 0, sizeof(*v));
        v->trustMode = 255;
        return true;
    }
    if ((u16(b + O(SCHEMA)) != 0x5343 && u16(b + O(SCHEMA)) != 0x5344 &&
         u16(b + O(SCHEMA)) != 0x5345) ||
        u32(b + O(COMMIT)) != 0x5343434du || u32(b + O(CRC32)) != crc(b, O(CRC32)) || n < 64 ||
        n > S2_CONNECTION_CA_MAX || b[O(HOST_LENGTH)] > 63 || b[O(PATH_LENGTH)] > 47 ||
        b[O(RESET)] > 1 || b[O(SEEDED)] > 1 || b[O(TRUST_MODE)] > 2 || b[O(RESERVED)])
        return false;
    memset(v, 0, sizeof(*v));
    memcpy(v->host, b + O(HOST), 64);
    memcpy(v->path, b + O(PATH), 48);
    if (v->host[b[O(HOST_LENGTH)]] || v->path[b[O(PATH_LENGTH)]] || !host(v->host) ||
        !path(v->path) || strlen(v->host) != b[O(HOST_LENGTH)] ||
        strlen(v->path) != b[O(PATH_LENGTH)])
        return false;
    v->port = u16(b + O(PORT));
    if (!v->port)
        return false;
    v->ipv4 = u32(b + O(IPV4));
    v->caLength = n;
    memcpy(v->request, b + O(REQUEST_ID), 16);
    memcpy(v->client, b + O(CLIENT_ID), 16);
    memcpy(v->server, b + O(SERVER_ID), 16);
    memcpy(v->bootstrap, b + O(BOOTSTRAP), 32);
    memcpy(v->ca, b + O(CA), n);
    memcpy(v->digest, b + O(PUBLIC_SHA256), 32);
    memcpy(v->epoch, b + O(PAIRING_EPOCH), 16);
    v->reset = b[O(RESET)] != 0;
    v->seeded = b[O(SEEDED)] != 0;
    v->trustMode = b[O(TRUST_MODE)];
    if ((u16(b + O(SCHEMA)) == 0x5343 && v->trustMode) ||
        (u16(b + O(SCHEMA)) == 0x5344 &&
         (!v->trustMode || (n != 224 && n != 256) || !memchr(v->ca + 32, 0, 192))))
        return false;
    return S2_CONNECTION_PublicDigest(crypto, v, check) && !memcmp(check, v->digest, 32);
}
bool S2_CONNECTION_Load(S2_CONNECTION_STORE *s, const S2_INSTALLATION_IO *io,
                        const S2_CONNECTION_CRYPTO *crypto) {
    uint8_t b[2][S2_CONNECTION_RECORD_SIZE];
    bool valid[2];
    unsigned i;
    int chosen;
    if (!s || !io || !io->read || !io->write || !io->sync || !crypto || !crypto->hash)
        return false;
    memset(s, 0, sizeof(*s));
    s->io = *io;
    s->crypto = *crypto;
    s->active = -1;
    for (i = 0; i < 2; i++)
        if (!io->read(io->user, i, 0, b[i], sizeof(b[i]))) {
            s->result = S2_INSTALLATION_IO_ERROR;
            return false;
        }
    for (i = 0; i < 2; i++)
        valid[i] = (u16(b[i] + O(SCHEMA)) == 0x5343 || u16(b[i] + O(SCHEMA)) == 0x5344 ||
                    u16(b[i] + O(SCHEMA)) == 0x5345) &&
                   u32(b[i] + O(COMMIT)) == 0x5343434du &&
                   u32(b[i] + O(CRC32)) == crc(b[i], O(CRC32));
    if (!valid[0] && !valid[1]) {
        bool empty = true;
        size_t j;
        for (i = 0; i < 2; i++)
            for (j = 0; j < sizeof(b[i]); j++)
                if (b[i][j] != 255)
                    empty = false;
        s->result = empty ? S2_INSTALLATION_EMPTY : S2_INSTALLATION_INVALID;
        erase(b, sizeof(b));
        return true;
    }
    chosen =
        valid[1] &&
                (!valid[0] ||
                 ((uint32_t)(u32(b[1] + O(GENERATION)) - u32(b[0] + O(GENERATION))) != 0 &&
                  (uint32_t)(u32(b[1] + O(GENERATION)) - u32(b[0] + O(GENERATION))) < 0x80000000u))
            ? 1
            : 0;
    if (!decode(b[chosen], crypto, &s->value)) {
        s->result = S2_INSTALLATION_INVALID;
        erase(b, sizeof(b));
        return true;
    }
    s->active = chosen;
    s->generation = u32(b[chosen] + O(GENERATION));
    s->result = s->value.trustMode == 255 ? S2_INSTALLATION_EMPTY : S2_INSTALLATION_OK;
    erase(b, sizeof(b));
    return true;
}
static bool commit(S2_CONNECTION_STORE *s, const S2_CONNECTION_VALUES *v) {
    uint8_t b[S2_CONNECTION_RECORD_SIZE], check[S2_CONNECTION_RECORD_SIZE], zero[4] = {0};
    unsigned target = s->active == 0 ? 1 : 0;
    bool ok;
    encode(b, v, s->generation + 1);
    ok = s->io.write(s->io.user, target, O(COMMIT), zero, 4) && s->io.sync(s->io.user) &&
         s->io.write(s->io.user, target, 0, b, O(COMMIT)) && s->io.sync(s->io.user) &&
         s->io.read(s->io.user, target, 0, check, O(COMMIT)) && !memcmp(check, b, O(COMMIT)) &&
         s->io.write(s->io.user, target, O(COMMIT), b + O(COMMIT), 4) && s->io.sync(s->io.user) &&
         s->io.read(s->io.user, target, 0, check, sizeof(check)) &&
         !memcmp(check, b, sizeof(check));
    if (ok) {
        s->value = *v;
        s->generation++;
        s->active = (int)target;
        s->result = S2_INSTALLATION_OK;
    } else
        s->result = S2_INSTALLATION_IO_ERROR;
    erase(b, sizeof(b));
    erase(check, sizeof(check));
    return ok;
}
bool S2_CONNECTION_Save(S2_CONNECTION_STORE *s, const S2_CONNECTION_VALUES *input) {
    S2_CONNECTION_VALUES v;
    bool matching;
    if (!s || !input || !s->io.write)
        return false;
    matching = s->active >= 0 && same(&s->value, input);
    if (s->active >= 0 && !memcmp(s->value.request, input->request, 16))
        return matching && s->value.reset == input->reset;
    v = *input;
    if (matching && !v.reset) {
        memcpy(v.epoch, s->value.epoch, 16);
        v.seeded = s->value.seeded;
    } else {
        memcpy(v.epoch, v.request, 16);
        v.seeded = false;
    }
    {
        bool ok = commit(s, &v);
        erase(&v, sizeof(v));
        return ok;
    }
}
bool S2_CONNECTION_Delete(S2_CONNECTION_STORE *s) {
    S2_CONNECTION_VALUES empty;
    uint8_t blank[64];
    size_t offset;
    unsigned other;
    if (!s || !s->io.write)
        return false;
    if (s->active < 0 || s->value.trustMode != 255) {
        memset(&empty, 0, sizeof(empty));
        empty.trustMode = 255;
        if (!commit(s, &empty))
            return false;
    }
    other = s->active == 0 ? 1 : 0;
    memset(blank, 255, sizeof(blank));
    for (offset = 0; offset < S2_CONNECTION_RECORD_SIZE; offset += sizeof(blank)) {
        size_t n = S2_CONNECTION_RECORD_SIZE - offset;
        if (n > sizeof(blank))
            n = sizeof(blank);
        if (!s->io.write(s->io.user, other, offset, blank, n))
            return false;
    }
    if (!s->io.sync(s->io.user))
        return false;
    s->result = S2_INSTALLATION_EMPTY;
    return true;
}
bool S2_CONNECTION_MarkSeeded(S2_CONNECTION_STORE *s) {
    S2_CONNECTION_VALUES v;
    bool ok;
    if (!s || s->active < 0)
        return false;
    if (s->value.seeded)
        return true;
    v = s->value;
    v.seeded = true;
    ok = commit(s, &v);
    erase(&v, sizeof(v));
    return ok;
}
