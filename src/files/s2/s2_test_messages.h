#ifndef S2_TEST_MESSAGES_H
#define S2_TEST_MESSAGES_H
#include "s2_limits.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define S2_TEST_MESSAGE_MAX 1024u
#define S2_TEST_VERSION "v1.0.0"
/* Communication diagnostic: optional real controller identity and supplied
 * power measurements; NOT_CONTROLABLE only. No pump/control dependencies. */
typedef struct {
    bool active,failed,cemHandshake,negotiated,handshakeAck,detailsAck,selected,measurementAck,rejectedControl;
    uint32_t received,sent,rejected;
    bool deviceIdentity,connectMode;
    char serial[24],firmware[16];
    char resource[65],handshakeId[37],detailsId[37],measurementId[37],cemId[65],responseId[65];
    char queue[S2_TEST_QUEUE_DEPTH][S2_TEST_OUTPUT_MAX];
    size_t head,count;
    bool (*random)(void *,uint8_t *,size_t);
} S2_TEST_MESSAGES;
bool S2_TEST_Start(S2_TEST_MESSAGES *,const char *resourceId,bool (*random)(void *,uint8_t *,size_t));
/* Hardware identity: stable resource ID derived from EUI-64, separate from the
 * paired S2 Connect node UUID. Rejects all-zero/all-FF EUI. Version uses the
 * existing Tulip major*1000000 + minor*1000 + patch encoding. No storage IO. */
bool S2_TEST_StartDevice(S2_TEST_MESSAGES *,const uint8_t eui[8],uint32_t firmwareVersion,
    bool (*random)(void *,uint8_t *,size_t));
bool S2_TEST_StartConnectDevice(S2_TEST_MESSAGES *,const uint8_t[8],uint32_t,bool (*)(void *,uint8_t *,size_t));
/* Complete UTF-8 text from the WebSocket callback; queues replies only. */
bool S2_TEST_Receive(void *,const char *,size_t);
const char *S2_TEST_Peek(const S2_TEST_MESSAGES *);
void S2_TEST_Sent(S2_TEST_MESSAGES *);
bool S2_TEST_Measurement(S2_TEST_MESSAGES *,const char *utcTimestamp);
/* Real single-phase active power in 0.1 W. Repeat after prior acknowledgement.
 * Timestamp is the UTC observation time supplied by the meter adapter. */
bool S2_TEST_PowerMeasurement(S2_TEST_MESSAGES *,const char *utcTimestamp,uint32_t deciwatts);
void S2_TEST_Reset(S2_TEST_MESSAGES *);
#endif
