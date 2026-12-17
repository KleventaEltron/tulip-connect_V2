#include "s2_pair_receipt.h"
#include <files/s2/s2_token_store_same54_hw.h>
#include <string.h>
#define O(name) SEEP_OFFSET_S2_PAIR_RECEIPT_##name
typedef char
    receipt_layout[(SEEP_ADDR_S2_PAIR_RECEIPT_SLOT0 >= 148 &&
                    SEEP_ADDR_S2_PAIR_RECEIPT_SLOT1 >=
                        SEEP_ADDR_S2_PAIR_RECEIPT_SLOT0 + SEEP_S2_PAIR_RECEIPT_RECORD_SIZE &&
                    SEEP_ADDR_S2_PAIR_RECEIPT_SLOT1 + SEEP_S2_PAIR_RECEIPT_RECORD_SIZE <=
                        SEEP_ADDR_S2_INSTALLATION_SLOT0)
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
    if (slot > 1 || offset > SEEP_S2_PAIR_RECEIPT_RECORD_SIZE ||
        length > SEEP_S2_PAIR_RECEIPT_RECORD_SIZE - offset)
        return fail(s, S2_SEE_ARGUMENT);
    return true;
}
static size_t address(unsigned slot, size_t offset) {
    return (slot ? SEEP_ADDR_S2_PAIR_RECEIPT_SLOT1 : SEEP_ADDR_S2_PAIR_RECEIPT_SLOT0) + offset;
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
static bool receiptHardwareInit(S2_INSTALLATION_SAME54 *s, S2_INSTALLATION_IO *io) {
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

static S2_INSTALLATION_SAME54 hardware;
static S2_INSTALLATION_IO io;
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (i * 8));
}
static uint32_t crc(const uint8_t *p, size_t n) {
    uint32_t v = ~0u;
    while (n--) {
        v ^= *p++;
        for (unsigned i = 0; i < 8; i++)
            v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0);
    }
    return ~v;
}
bool S2_PAIR_RECEIPT_Load(S2_PAIR_RECEIPT *r) {
    uint8_t b[SEEP_S2_PAIR_RECEIPT_RECORD_SIZE];
    bool valid = false;
    if (!r || !receiptHardwareInit(&hardware, &io))
        return false;
    memset(r, 0, sizeof(*r));
    r->slot = -1;
    for (unsigned slot = 0; slot < 2; slot++) {
        if (!io.read(io.user, slot, 0, b, sizeof(b)))
            return false;
        if (get32(b + O(COMMIT)) != 0x34525053)
            continue;
        /* A fully committed but corrupt receipt must never fall back to an
         * older serial and replay a previously accepted one-shot command. */
        if (b[0] != 0x50 || b[1] != 4 || get32(b + O(CRC32)) != crc(b, O(CRC32)) ||
            !get32(b + O(SERIAL)))
            return false;
        if (valid && (int32_t)(get32(b + O(GENERATION)) - r->generation) <= 0)
            continue;
        r->action = b[O(ACTION)];
        r->state = b[O(STATE)];
        r->serial = get32(b + O(SERIAL));
        memcpy(r->request, b + O(REQUEST_ID), 16);
        r->expires = get32(b + O(EXPIRES_AT));
        r->error = b[O(ERROR)];
        r->hold = b[O(HOLD)];
        r->generation = get32(b + O(GENERATION));
        r->slot = (int)slot;
        valid = true;
    }
    return true;
}
bool S2_PAIR_RECEIPT_Save(S2_PAIR_RECEIPT *r) {
    uint8_t b[SEEP_S2_PAIR_RECEIPT_RECORD_SIZE] = {0}, zero[4] = {0};
    unsigned slot;
    if (!r || !r->serial || !io.write)
        return false;
    slot = r->slot == 0 ? 1 : 0;
    b[0] = 0x50;
    b[1] = 4;
    b[O(ACTION)] = r->action;
    b[O(STATE)] = r->state;
    put32(b + O(SERIAL), r->serial);
    memcpy(b + O(REQUEST_ID), r->request, 16);
    put32(b + O(EXPIRES_AT), r->expires);
    b[O(ERROR)] = r->error;
    b[O(HOLD)] = r->hold;
    put32(b + O(GENERATION), r->generation + 1);
    put32(b + O(CRC32), crc(b, O(CRC32)));
    put32(b + O(COMMIT), 0x34525053);
    if (!io.write(io.user, slot, O(COMMIT), zero, 4) || !io.sync(io.user) ||
        !io.write(io.user, slot, 0, b, O(COMMIT)) || !io.sync(io.user) ||
        !io.write(io.user, slot, O(COMMIT), b + O(COMMIT), 4) || !io.sync(io.user))
        return false;
    r->generation++;
    r->slot = (int)slot;
    return true;
}
