# Logging recovery and streaming changes

This change targets Ethernet/cloud logging reliability while S2 runs alongside it.
No CEM/pump-control logic, endpoint credentials, EEPROM layout, bootloader offsets,
application heap setting or logging intervals were changed. No shared-stack reset
was added to logging. The existing shared network manager retains ownership.

## Allocation

Harmony TCP default TX is now 4096 bytes, RX stays 1024 bytes, TCP/IP heap stays
65536 bytes. Both src/config/default/configuration.h and the saved tcpipTcp user
value in tulip_connect.X/sam_e54_rs485.mc3 were updated so regeneration retains it.
The installed TCP driver allocates these FIFOs when opening a socket. Applying a
smaller TCP_OPTION_TX_BUFF after opening would still need the original 16 KB
allocation to succeed and would temporarily allocate another buffer.

This default also applies to S2 and other Harmony TCP clients. It is intentional:
S2 already handles partial I/O, and logging now does too. It saves 12288 bytes of
TCP/IP heap per open TCP socket compared with 16384-byte TX, before unchanged RX/
control/packet overhead. With logging and one S2 socket it saves about 24 KB.
Application plaintext chunks and HTTP payload sizes are independent of TCP FIFO
size; large TLS records/certificates and bodies are streamed. Actual concurrent
TLS heap/latency behavior still needs the board test below.

## Nonblocking upload

New files: src/files/logging_http.c/.h. Both MPLAB configurations register them.
The portable TX engine sends at most 512 bytes per task call, retains pointers/
offsets over short/zero writes, checks invalid backend counts and uses a 15-second
monotonic no-progress deadline. It calls the producer once at most per tick and
never pumps the network stack recursively. The old spin-based socketWriteAll and
unchecked active NET_PRES_SocketWrite paths were replaced by this one path.

logging.c now produces the realtime JSON one device at a time using the existing
8192-byte device buffer. It preserves controller + mandatory WL1 + cascade-selected
WL2..WL16, data-field construction, endpoint, auth and timestamp conventions.
The old measuring pass and duplicate 8192-byte buffer were removed. Realtime POST
uses standard HTTP/1.1 chunked transfer instead of a two-pass Content-Length:
values changing between measuring and sending can no longer corrupt that length.
No compression is introduced. The live backend's acceptance must be checked on
hardware; host tests independently decode and parse the emitted HTTP/JSON.

Settings overview keeps its existing CSV order: six exact half-open Modbus ranges
then the six ordered 8/16-bit EEPROM lists, including existing mode mirror writes.
It gathers at most 64 values into a stable 512-byte piece per producer call and
frames every piece as a complete HTTP chunk. Headers, CRLF and final zero chunk
are all checked/paced. A legacy-layout fixture independently validates CSV order.
Unchanged silent/boost mirrors skip redundant EEPROM writes during retries.
The original mirror values and actual setting-address handlers are
preserved. No synchronous network wait remains in the active send path; hardware
EEPROM reads/writes and existing data formatting are still synchronous operations.

## Receiving and applying settings

The receiver reads at most 512 bytes per call into the existing 4096-byte raw HTTP
buffer (plus terminator). It drains available TLS plaintext before treating a
transport disconnect as EOF. A disconnect, empty read, reset or full buffer is not
success by itself. Completion uses counted framing with case-insensitive headers,
Content-Length, chunked sizes/extensions/trailers or explicitly close-delimited
responses. Chunk payload is not scanned for a fake terminating substring.

Conflicting/duplicate lengths, unsupported encodings, invalid chunks, truncated
bodies, extra bytes, oversized responses and non-2xx status fail the attempt.
Decoded complete bodies are compacted in place; a separate 4096-byte dechunk
buffer is no longer needed. The same bounded reader handles settings POST replies.
204 empty responses are recognized; JSON-bearing GET/POST bodies must contain a
complete JSON object. Other successful settings POST responses need valid HTTP
framing/status, not a new application-specific JSON schema.

JSON preprocessing bounds nesting to 12 and string-token count to 512, rejects
raw/decoded NUL and trailing garbage. Settings update batches must be arrays with
at most the existing MAX_SETTINGS=50 entries. Every address/value must be a
nonempty string, fully parseable and fit the existing 16-bit API (signed negative
values down to -32768 remain supported). The whole batch is validated before any
setter runs, so a malformed later item cannot leave a partially applied batch.
Invalid batches now fail instead of silently dropping/truncating items. Actual
processModbusSettingsFromServer mapping and control behavior were not altered.

## Owner/recovery behavior

app_logging_tasks.c calls the TX pump while active and waits for it to finish
before reading/processing responses. The 200-second overall attempt limit retains
the existing timer-ISR fallback; the ISR still only signals the main loop. DNS
has a 10-second phase limit, other normal setup phases 30 seconds, receiving has
a 15-second no-progress limit, and the existing settle-wait phases retain their
longer allowance. Time arithmetic supports monotonic millisecond wrap.

Failure/network loss closes only logging's socket, discards its partial I/O,
stops the timer and releases only its owned logging lock. Failed work is retained
as full-log/settings-only retry intent. Delays are 5, 10, 20, 40, then 60 seconds,
with 60-second retries thereafter until recovery. Offline waiting doesn't consume
new timer events or open sockets; repeated down notifications don't multiply
failures. A retry forces a fresh query for the logging hostname, not global cache
clearing. Success resets the backoff. Regular logging timers are otherwise unchanged.

A complete response that forbids reuse leads to a new TCP/TLS connection for the
next GET/settings POST, preserving the job and its lock. It does not restart or
replay an already successful realtime POST within that attempt. Actual retries
after ambiguous delivery may still create duplicate server-side records; exactly-
once semantics require a server-supported idempotency contract, not TCP alone.

Overview-required flags survive failed sends and are cleared only after a complete
successful overview response. A display-change revision prevents acknowledging a
later edit with an earlier upload. A failed send cannot fall through into waiting
for confirmation. Startup/interface checks defer to the shared manager instead
of requiring every inactive secondary interface to be ready. Logging requests an
SNTP refresh only when no usable timestamp is available.

UART markers: `Logging transaction completed successfully`,
`Logging recovery: retry in ... ms`, `Logging phase timeout: state=...`,
`Logging I/O failed; closing and retrying`, and `Logging HTTP failure: ...`.
Socket allocation diagnostics still report actual occupied sockets, free/total/
largest TCP/IP heap. Headers/auth tokens are not printed by the new send path.

## Verification

- tests/logging_http: partial/blocked sends, 8 KB piece, stall/wrap/backend errors;
  every byte prefix of framed replies, mixed-case headers, lengths/chunks/trailers/
  EOF, malformed/conflicting framing and error statuses. Python's standard HTTP
  decoder independently validates the generated chunked request.
- tests/logging_stream: actual extracted producers/receiver plus real HTTP pump
  and cJSON, 17-device upload through a simulated 4 KB window, short writes and
  backpressure, settings CSV against a captured legacy layout, decoded responses,
  rejection of malformed whole batches and negative 16-bit setting values.
- tests/logging_recovery: complete unchanged application source against hardware
  doubles; retry/backoff, forced DNS refresh, 5-minute cable loss, lock release,
  blocked-send waiting, read timeout, server-requested reconnect, pending overview
  retries and later display edits.
- Existing logging socket ownership/1000-close cycles and shared-network tests.

These doubles don't emulate the real Harmony heap or full TLS record processing.
Strict XC32 compilation passes for the changed modules; preexisting generated
callback casts/unused helpers are suppressed in verification only. Full-link
verification uses existing project objects with recompiled changed modules and
actual 4096-byte TCP initialization, retaining heap=160000 and an explicit
8192-byte minimum stack check. Programmer ROM origin remains 0x0 in this artifact;
no linker/bootloader configuration was changed and nothing was flashed.
Memory summary: program 474839 bytes, static data 80155 bytes. The 181989 bytes
outside static data still need to cover heap/stack; they are not free after heap.
This is roughly 11.6 KB less static data than the prior compact S2 bench build.
A full Clean and Build in MPLAB is still required for the chosen device configuration.

## Hardware acceptance

1. Keep the existing dummy CEM and UART capture; Clean and Build, add existing
   logging_http.c/.h if the IDE view hasn't refreshed, then program the bench unit.
2. Confirm S2 PASS and successful normal uploads in the actual logging backend,
   including a full realtime cycle and settings-only cycle. UART success alone is
   HTTP acknowledgement, not proof of the database contents.
3. Disconnect Ethernet for five minutes, reconnect and observe retained logging
   work retry automatically. Check for successful upload without resetting the unit,
   no steady allocation failures and continued S2 recovery.
4. Repeat short cable interruptions during handshake/upload/response. Confirm no
   lock remains held, no partial settings batch is applied, and other tasks continue.
5. Check overview round-trip after a controlled display setting change. Only use
   a suitable bench setting; do not trigger resets or unsafe heat-pump commands.
6. Leave both services running and monitor errors, backend data and heap behavior.
   These runtime/production-service checks have not been performed by the agent.


## Overnight DNS failures (state 6)

State 6 is WAIT_ON_DNS, before TCP/TLS setup. Logging now distinguishes pending
DNS from terminal errors and reports the actual Harmony result. Pending lookup
still has a ten-second application deadline. Terminal failures immediately close
the attempt, release the lock and use the existing retry backoff.

On retry, remove only HOST with TCPIP_DNS_RemoveEntry and then call Resolve.
The bundled dns.c forced-query path clears COMPLETE but retains ENTRY_TIMEOUT
for an existing entry. Its timeout scheduler skips retransmission while that flag
is set. Recreating this single entry clears the stale timeout state and restarts
the query retry budget while keeping other hostnames and the shared stack running.
No vendor source, DNS server configuration, buffers or S2 settings were changed.

A state-6 screenshot cannot identify the original DNS outage. New result logs
separate pending/no-reply from missing entry, DNS timeout, unavailable service,
cache exhaustion and UDP socket errors. Re-run the overnight test and retain the
first failure as well as subsequent retries. A network capture can distinguish
missing queries/replies from replies rejected by the embedded resolver.


## Shared DNS socket destination correction

The 13 November follow-up run still reached repeated result=-5 (DNS server timeout),
after an initial failure during connection setup. The application-level cache
refresh was therefore insufficient to resolve the observed hardware issue.

A separate, reproducible defect exists in the bundled Harmony `_DNS_Send_Query`:
one UDP socket is shared by all cached hostnames, but `sktUpdate` compares only
that hostname entry's old/new interface and DNS server index. An unchanged entry
can therefore skip socket setup even when another query used a different server,
a reused hash entry retains old selection fields, or DHCP changed DNS/local IP
without changing the interface pointer/index.

The local patch in `src/config/default/library/tcpip/src/dns.c` reapplies local
binding and the selected DNS address for every outgoing query. It also checks
remote-address and destination-port setup failures before flushing. The existing
ARP cleanup condition is retained. No public DNS server, static logging-server IP,
shared stack reset or additional heap allocation is introduced.

`tests/dns_query/run_tests.py` extracts the actual query sender unchanged and
executes it against controlled UDP/network IO. The original sender fails the
stale-destination assertion; the patched sender passes reused-entry, alternating
server, changed DHCP DNS/local IP and setup-error scenarios. This is a sender
regression test, not an emulation of the entire DNS parser, network or DHCP client.
Host logging/network/S2 session regressions and XC32/full firmware link passed.

This confirms a software defect, not the cause of the captured field failure.
Hardware reproduction and an overnight run are still needed. If DNS timeouts
persist, capture DNS/ARP/DHCP traffic at the board's network segment and compare
query destination, configured resolver, replies and transaction IDs. Record whether
Ethernet reconnect or controller reset restores operation.

**Harmony regeneration:** this fix modifies bundled generated/vendor source.
After regeneration or a Harmony library upgrade, review/reapply the patch unless
the replacement version fixes the shared-socket issue. Run the DNS regression
again. The new test directory stays outside the MPLAB firmware project and needs
no Add Existing File entry. Clean and Build before hardware verification.


## Recurring multi-hour outage: diagnostic build (16 November)

Later hardware feedback still reports alternating working and multi-hour failing
periods. The retained console contains only the capped retry message, so the
failure phase of that run cannot be identified. The DNS fixes are not considered
hardware-verified solutions to this recurring issue.

Every failed attempt now prints network IP/gateway/DNS addresses, interface-ready
state, DNS service/time/pending/cache usage and TCP/IP heap free/largest block.
The retry line itself includes state, DNS result and uptime, plus an uncapped
(saturating uint32) consecutive failure count. The existing failure 1..5 remains
the backoff level, not a permanent blocked state. dns=999 means the attempt did
not fail in WAIT_ON_DNS; it is a diagnostic sentinel, not a Harmony error code.
The hardware deadline path also prints its state. These additions read state and
print diagnostics; they do not reset networking or change retry timing.

Clean and Build, flash, and preserve the three-line failure snapshots from both
the beginning of an outage and its later recovery. If only a console tail remains,
its repeated retry lines now identify the phase. Compare IP/DNS changes, cache
counts and heap trends. To identify missing queries versus rejected/lost replies,
a DNS/ARP/DHCP packet capture on the board's network segment is still required.
No new firmware source files or EEPROM allocation were added. Host logging/DNS
regressions and the XC32 full firmware link passed; long-run hardware validation
and the root cause remain open.


## Captured TLS stall and corrections (16 November)

The detailed UART capture identifies state 9 (WAIT_FOR_SSL_CONNECT), TCP connection
opened, hardware deadline after approximately 30 seconds, DNS pending=0 and
heap-free around 42–44 KB after cleanup. dns=999 is the non-DNS-phase sentinel.
This capture is not a DNS resolution failure and does not show obvious heap
exhaustion. It does not reveal which handshake flight stopped progressing.

The logging NET_PRES SNI was hardcoded to test.tulip-wise.com while the active
logging HOST is admin.tulip-wise.com. NET_PRES_SNI_HOST_NAME now derives from HOST
in credentials.h, keeping DNS, HTTP Host and TLS server-name selection consistent.
This mismatch is confirmed in source; it is not proof of the multi-hour stall's
cause. The separate S2 TLS configuration is unchanged.

The actual NET_PRES read/write callbacks now bound each operation to readiness,
preserve signed backend errors, translate zero-byte nonblocking results to WANT,
and report closed TCP rather than wait indefinitely. SNI-setup failure now frees
the newly allocated wolfSSL session. The application also checks TCP connectivity
before reporting TLS negotiation busy.

Failure diagnostics run before socket cleanup and include peer IPv4/port, TCP
state, TX/RX pending bytes, negotiating/secure flags and configured SNI. Therefore
heap snapshots now include live failed-connection allocations; compare like phases
rather than directly comparing against the older post-cleanup heap readings.

Tests in tests/logging_tls extract the actual callbacks and provider Open routine.
They cover configured SNI, partial/zero/negative IO, connection loss and setup
cleanup. Logging/socket/streaming and S2 TLS/session regressions passed, together
with XC32 compilation and the full SAME54 link. No new firmware files or buffer,
EEPROM, TLS-verification or timeout-policy changes were made.

Clean and Build before the next board run. If state 9 persists, retain the new
Logging connection snapshot and capture TCP/TLS packets or correlate server-side
TLS logs for that peer/time. Distinguish no ServerHello, remote close/reset and
incomplete client/server handshake flights before choosing further changes.
The hardware multi-hour reliability issue remains unconfirmed as resolved.

Harmony regeneration must preserve the local corrections in net_pres_enc_glue.c
and the SNI binding in net_pres_enc_glue.h, or replace them with equivalent fixed
generated code. Tests remain outside the MPLAB firmware project.


## Established TCP with 129 bytes pending (17 November)

The next hardware capture still shows TLS negotiation timing out. The peer is
167.71.75.39:443, TCP_state=3 (ESTABLISHED), tx_pending=129, rx_pending=0,
negotiating=1, secure=0 and SNI=admin.tulip-wise.com. DNS has no pending lookup.
Thus the corrected SNI has not resolved the recurring hardware failure.

In this Harmony version, txPending is total occupied TCP TX FIFO space, including
unsent and sent/unacknowledged bytes. It cannot distinguish a failure to transmit
from missing acknowledgements. rx_pending=0 describes the current queue, not the
total number of bytes received over the handshake. No particular TLS handshake
flight is identified solely from the number 129.

A read-only diagnostic getter was added inside tcp.c with declarations in the new
header library/tcpip/tcp_diagnostics.h. It preserves TCP_SOCKET_INFO ABI, uses no
persistent allocation and changes no socket flags, timers or retry policy.
Failure output now adds Logging TCP detail: unsent, unacked, remote_window,
retries, enabled retry/automatic timers and their tick deadlines/frequency.

Interpretation:
- unsent=129, unacked=0: these bytes have not advanced to the TCP sent region;
  inspect remote_window and transmission/timer progress.
- unsent=0, unacked=129: bytes have advanced to sent/unacknowledged state;
  inspect retries and the packet path. This does not prove NIC wire transmission
  or arrival at the server; downstream queues, ARP and routing can still intervene.
- remote_window=0: the peer-advertised receive window prevents normal data sending.

Tests extract the actual getter and cover ring wrap, invalid sockets/buffers and
unchanged socket state. Logging recovery/socket/TLS regressions and the XC32 full
firmware link passed. The getter needs no new firmware source registration: tcp.c
was already included; the new header can optionally be added to the MPLAB project
view. Clean and Build, then retain both Logging connection and Logging TCP detail
lines from the failure.

Missing HTTP access/application logs are expected when TLS never completes and
are not evidence that no TCP/TLS packets reached the server. Use a packet capture
on the server or board network segment, or TLS handshake logs, to establish that.
The root cause and a hardware-proven resolution remain open. Preserve this local
read-only diagnostic addition when regenerating/upgrading Harmony until no longer
needed or replaced by equivalent upstream diagnostics.


## Controlled full-stack recovery escalation (17 November)

Restores the stronger recovery capability found in V2.0.20/21, while keeping all
shared-stack ownership in NETWORK_MANAGER and all teardown outside interrupts.

Logging still closes and retries individual connections normally. It requests
shared-stack recovery only after at least five consecutive online DNS/connection/
TLS setup failures spanning at least 300000 ms from the first counted failure.
A successfully negotiated TLS channel, a successful transaction, or a network-down
callback clears that escalation streak. HTTP response/application failures after
TLS succeeds do not count. The hardware timer still only sets a flag; its task-side
handler now records a connection failure without treating it as physical cable loss.

NETWORK_MANAGER_RequestRecovery queues a request; it never tears down synchronously.
It accepts only a sampled READY stack with valid timing, no pending request and no
restart within the preceding 900000 ms (15 minutes). Actual automatic recoveries
also start this cooldown; existing automatic startup/error/address recovery is not
blocked by the client-request cooldown. Link/address/readiness changes cancel an
unserved request, avoiding a delayed restart after the underlying situation changes.

At the next ready manager poll, all registered clients are notified to close their
sockets before TCPIP_STACK_Deinitialize. Logging, S2 channel and S2 session owner
already register these callbacks. The manager waits its existing 5000 ms retry
interval, starts a new stack, and reacquires network readiness. Client state machines
then reconnect. This is not a controller reset; pump control and bootloader execution
are not changed. S2 communication is briefly interrupted, and fresh authentication
is required. Time/DHCP availability may extend the reconnection interval.

Logging's pending job/overview and ordinary backoff are retained. A blocked HTTP
server can therefore continue returning errors without triggering reset storms.
A genuinely unreachable connection can trigger another recovery only after both
logging's failure window and the manager cooldown permit it.

Configuration constants:
- LOGGING_RECOVERY_FAILURES = 5 and LOGGING_RECOVERY_WINDOW_MS = 300000 in
  src/app_logging_tasks.c.
- NETWORK_MANAGER_RECOVERY_COOLDOWN_MS = 900000 in src/files/network_manager.h.
No new EEPROM settings or firmware source files are required.

Expected UART sequence during persistent setup failure:
1. Logging recovery: requested shared TCP/IP restart after persistent connection/TLS failures
2. Network recovery: restarting shared TCP/IP stack after persistent client failure
3. Stack/network readiness returns; logging retries and S2 starts a fresh session.
A restart is a recovery attempt, not proof that the original cause has been removed.

Host tests cover both threshold conditions, millisecond wrap, hardware-ISR deferral,
success resetting the streak, HTTP/cable failure exclusions, deferred teardown,
logging/S2 cleanup before deinitialization, reinitialization, exact cooldown boundary
and cancellation on link loss. Existing logging/socket/TLS and S2 app/session/TLS
regressions passed. XC32 compilation and full SAME54 link passed. Hardware overnight
verification remains pending: Clean and Build, flash, keep the PC CEM awake, retain
all failure/restart messages, and confirm services return without a controller reset.
