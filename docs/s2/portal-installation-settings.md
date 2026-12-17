# Pairing command contract version 4 - implemented manual RM-initiator flow

Shared portal/firmware contract, 25 November 2026. Firmware implementation and
host/target build checks cover the manual pairing-URL + CEM-code flow below.
The Connect is the LAN Resource Manager and HTTPS/WebSocket client; the CEM is
the server. This is not a declaration of complete S2 feature conformance or
physical-hardware qualification. No hardware has been flashed or deployed.
C030-C035 commissioning/activation and schema-3 (509-word) CSV reports remain
unchanged. The old s2_connection bootstrap import remains a legacy API, not the
normal UI/provisioning path. No additional portal wire-format change is needed.

## Authenticated commands from portal to Connect

Use the existing settings GET response, endpoint-only (settings_updates empty):

```json
{"settings_updates":[],"s2_pairing":{"schema":4,"request_id":"00112233-4455-4677-8899-aabbccddeeff","serial":1,"expires_at":1795600000,"action":"inspect","pairing_url":"https://cem.local/pairing/","network":"LAN","ipv4_override":"","node_id":"","pairing_code":""}}
```

Exactly these keys. schema=4, serial integer 1..4294967295 monotonically increasing
PER DEVICE across all pairing commands, expires_at integer Unix UTC seconds.
The examples' expiry is illustrative and must be replaced with a fresh value.
request_id lowercase nonzero UUID. Each new user action has a new serial and UUID;
retry identical commands with unchanged identity/expiry. The device durably
records serial/UUID before side effects; identical replay never restarts an
attempt, older/equal-conflicting serials are rejected. After reboot an accepted
nonterminal command becomes interrupted, not replayed with a stale code. Codes
are RAM-only and wiped at terminal/cancel/timeout/reboot. No automatic retry of
failed PIN attempts. Receive expiry must be in the future and at most 300 seconds
from trusted device UTC; unavailable clock prevents starting a command.

Actions: inspect, prepare, pair, cancel, unpair.
- inspect: pairing_url/network/optional route; node_id/code empty. Negotiate API,
  retrieve LAN endpoint/node descriptions. WAN has no LAN listing operations.
- prepare: URL/network/route and selected node UUID; code empty. Send standard
  LAN preparePairing signal. WAN skips this LAN-only operation.
- pair: URL/network/route, optional selected node UUID and required pairing code.
  URL+alias-containing code may identify node without inspect/selection. A known
  node UUID takes precedence and is never sent together with nodeIdAlias.
- cancel: all URL/network/route/node/code strings empty; cancel current operation,
  best-effort finalizePairing(success=false)/cancelPreparePairing as applicable.
- unpair: all those strings empty; explicit protocol unpair of stored relation,
  separate from OFF. Close session, negotiate session API then authenticated
  /unpair; clear local security only after HTTP 204. HTTP 401 is ambiguous and retains
  local credentials; an already absent local relation is an idempotent no-op. Connection failure is reported, not disguised as OFF.

pairing_url is HTTPS with lowercase DNS host <=63, total <=191 characters,
trailing slash, NO /vN API suffix, query, fragment, userinfo or redirects. Initial
path <=95; selected version appends v1/. Network is LAN or WAN for inspect/
prepare/pair; WAN requires public PKI and never downgrades to untrusted LAN.
ipv4_override is empty or canonical permitted IPv4 route, same constraints as v3;
TLS identity remains DNS. IPv6 transport and DNS-SD autodiscovery are not claimed.
node_id empty or lowercase UUID. pairing_code is token (4..64 alphanumeric) or
alias-token (alias 1..32 alphanumeric, one dash, token 4..64). Maximum combined
97 chars. Portal must not flash/log/repopulate code values or return them in
status. Generated/bootstrap token, UUID, session API URL and trust must NOT be
manual user inputs in this flow.

A real requestPairing attempt is bounded by 15 seconds; the 300-second portal
expiry is not a protocol-attempt timeout. Responder codes are normally short-lived;
a failed code needs a new explicit action. Existing pairing is not removed merely
because inspection/new pairing starts. It is replaced only after successful
protocol finalization and durable local adoption; ambiguous outcomes are reported.

## Device status to portal (explicit new authenticated endpoint)

Connect POSTs application/json using its EXISTING logging Authorization bearer to:
`/api/v1/s2/pairing-status?hardware_id=<existing Connect print hardware ID>`.
Portal returns 204. No portal-to-LAN CEM HTTP calls. Body <=2048 bytes:

```json
{"schema":4,"request_id":"00112233-4455-4677-8899-aabbccddeeff","serial":1,"state":"inspected","error":"none","expires_at":1795600000,"paired":false,"network":"LAN","pairing_url":"https://cem.local/pairing/","nodes":[{"id":"11111111-1111-4111-8111-111111111111","name":"CEM","role":"CEM"}],"selected_node_id":"","session_api_url":"","trust":"unpaired"}
```

State enum: idle, inspecting, inspected, preparing, prepared, pairing, paired,
cancelling, cancelled, unpairing, unpaired, failed, expired, interrupted, uncertain.
Error enum: none, invalid_command, stale_command, clock, unsupported, network,
tls, certificate_changed, api_version, limit, protocol, no_node, wrong_role,
invalid_code, incompatible, timeout, storage, remote, unpair_failed.
trust enum: unpaired, provisional, pinned, pki. nodes maximum 4 CEMs, each name
<=64 UTF-8 bytes and UUID; excess returns limit rather than silent selection.
selected_node_id is UUID or empty. session_api_url is learned automatically;
pairing_url/session URL must not contain secrets/query/credentials. paired reflects
the committed active relation, not a transient successful HMAC. Status/request
identity is separate from activation/commissioning CSV confirmation. Codes,
challenges, attempt IDs, access tokens and certificate DER are never reported.

Firmware requests settings every 5 seconds while logging is idle during inspect/prepared/
pairing windows independently of S2 ON, send dirty status promptly, and maintain
normal logging retry/backpressure semantics. Initial command pickup still uses
normal existing polling; the UI must wait for inspected/prepared status BEFORE
asking user for a short-lived CEM code. Terminal status retries are idempotent;
no requirement for a successful public-status POST before local pairing proceeds.

## Implemented protocol and qualification boundaries

Implement from official S2 Connect 1.0.0 and tagged OpenAPI v1.0:
https://docs.s2standard.org/s2-connect/1.0.0/discovery-pairing-authentication/
https://github.com/flexiblepower/s2-connect/tree/v1.0/openapi
Pairing URL version negotiation; LAN listing/prepare/cancel; requestPairing;
mutual HMAC-SHA256 (key=decoded challenge, message=ASCII token || leaf fingerprint
for LAN or domain for WAN); requestConnectionDetails; session API negotiation;
finalizePairing; credential/pin persistence; session/unpair. A pairing token is
never sent as a bearer/access token. CEM remains communication server and Connect
client. Do not send redundant Handshake/HandshakeResponse after S2 Connect session
negotiation. Certificate authenticity exception is confined to LAN pre-pairing;
name/time/signature/algorithm checks remain mandatory, then root is pinned after
proof. WAN uses firmware-owned public trust anchors, never the test certificate.
The following scope and limits apply to this implementation:

| Item | Implemented boundary |
|---|---|
| Direction | RM initiates pairing as HTTPS client; CEM is responder/server |
| Addressing | Explicit HTTPS DNS URL; canonical IPv4 routing override supported without changing TLS identity |
| Name resolution | Harmony unicast DNS; `.local` needs DNS resolution or an explicit route override |
| Not implemented | DNS-SD discovery, mDNS resolver, IPv6 transport, WAN registry, RM-responder/CEM-initiator long polling, inbound pairing server |
| LAN trust | Capture chain without application data, then a second strict handshake; validate names, dates, signatures and minimum key strengths; HMAC authenticates the leaf fingerprint; retain root pins only after confirmed finalization |
| Root/chain bound | Self-signed root DER <=2048 bytes and present in transmitted chain; at most 8 certificates; missing/unsupported root fails closed |
| TLS | TLS 1.2, ECDHE RSA/ECDSA AES-GCM suites, RSA >=2048 bits, ECC >=256 bits; no permanent verification-disable mode |
| HTTPS to WSS | Same origin policy remains enforced and WSS leaf fingerprint must match the session HTTPS certificate |
| WAN path | Public-PKI code path with embedded ISRG Root X1/X2 and DigiCert Global Root G2, subject to installed wolfSSL algorithm support; no bench CA or manual trust bypass; no live WAN CEM qualification performed |
| URL/path limits | Pairing URL <=191, hostname <=63, initial path <=95 bytes; learned selected session path including `/v1` <=47 bytes; IP-literal URLs and redirects not supported |
| Data limits | At most 4 CEM nodes, name <=64 UTF-8 bytes; compact firmware HTTP JSON body <=3072, HTTP headers <=512 bytes |
| Credentials | Access token Base64 <=256 chars (decoded 32..192 bytes); challenge decoded 32..128 bytes; attempt ID 32..256 visible characters |
| Control | NOT_CONTROLABLE; pairing/activation never enables physical CEM pump control |

The user-facing minimum firmware remains V2.0.24, accepting dot/hyphen notation,
without a prior capability-report gate. The next real release remains V2.1.1.
Firmware must be rebuilt consistently after the shared structure/header changes;
keep the S2 component compiled in and use C035 for runtime communication intent.

### Exact reboot/status rules

The durable receipt keeps request_id, serial, expires_at, action, outcome and
hold flags, not display metadata or codes. On reboot an accepted incomplete
operation becomes `interrupted`, with empty pairing_url, network, nodes,
selected_node_id and session_api_url. Portal must bind this special report to
the authenticated print + exact UUID + serial + expiry, without URL/network
matching for this state only, and stop delivering its old secret. Normal
progress/errors keep the original command URL/network.

An endpoint whose request UUID matches a receipt proves that a positive
finalize response was received before adoption. If its credentials validate,
reboot reconstructs full URL/network/node/session metadata and reports `paired`.
A committed unpair tombstone similarly allows safe completion of local erasure
and reporting `unpaired`. A lost finalize response or storage uncertainty holds
normal S2 sessions rather than guessing. Inspect/prepare do not clear an
uncertain relation. A fresh explicit successful pair or unpair resolves it.
OFF retains credentials and installation values; cancel is not unpair.

### Durable layout and compatibility

No legacy EEPROM setting or CSV position moves. The additional one-shot receipt
uses **88 bytes**: two 44-byte records at **[148,192)** and **[192,236)**.
[236,256) remains free. Named offsets are in eeprom.h:

| Offset | Size | Meaning |
|---|---:|---|
| 0 | 2 | Receipt schema bytes 0x50, 0x04 |
| 2 | 1 | Action: 1 inspect, 2 prepare, 3 pair, 4 cancel, 5 unpair |
| 3 | 1 | 1 accepted, 2 successful, 3 terminal/interrupted |
| 4 | 4 | Monotonic serial |
| 8 | 16 | Request UUID raw network-order bytes |
| 24 | 4 | Unix expires_at |
| 28 | 1 | Internal error enum; portal uses named JSON error |
| 29 | 1 | Hold normal S2 communication flag |
| 30 | 2 | Zero reserved |
| 32 | 4 | Generation |
| 36 | 4 | IEEE CRC32 over bytes 0..35 |
| 40 | 4 | Commit marker 0x34525053 |

Integers are little-endian. Clear inactive commit, flush, write body/CRC, flush,
write final commit, flush; retain the other valid generation. Acceptance is
durable BEFORE protocol I/O. Progress is RAM-only; retry delivery writes
nothing and never reuses a pairing code. Codes/nonces are never persisted.
Blank receipts require no startup write. Interrupted writes retain complete old
or new identity. A corrupt fully committed receipt fails closed rather than
falling back to an older serial and replaying an accepted operation. Existing bootloader EEPROM preservation remains required.

The existing endpoint slots **[304,1020)** and **[3072,3788)** and existing token
journals remain the same size. Legacy endpoint schema **0x5343** remains readable.
New paired schema **0x5344** uses byte **706** as trust mode (1 LAN pin, 2 PKI),
byte 707 remains zero. The former CA field at offset 208 contains 256 bytes of
paired metadata: communication root SHA256 [0,32), NUL-terminated pairing URL
[32,224), and pairing root SHA256 [224,256). The early 224-byte metadata form
remains readable. Legacy CA-import limit remains 448 bytes; normal pairing no
longer stores the root DER there. Automatically learned UUIDs/session path and
the existing public digest/epoch/CRC/commit fields remain in their existing
positions. Actual access tokens use the existing scoped token journal; the
legacy bootstrap field is zero for a normal pair. The local client node UUID
is stable UUIDv8 derived from all 64 EUI bits; installer does not enter it.

A successful new pair provisions a new credential scope and commits endpoint
metadata after confirmed finalizePairing. It never resets rotated credentials
on repeated delivery/reboot. Unpair first commits schema **0x5345** tombstone,
then scrubs the other endpoint record and both token records; interrupted
cleanup cannot resurrect the former endpoint. Commissioning is retained.
The public settings CSV is STILL schema 3, STILL 509 words, with unchanged v3
UUID/digest/readiness offsets. Schema 4 discriminates only pairing JSON commands
and the separate exact-13-key status JSON; never infer a layout from length.

### Validation recorded on 25 November 2026

- Actual portable C command parser accepted the shared Tulip Website
  `tests/Fixtures/s2-pairing.json` inspect/pair vectors using its now_utc.
- Actual C mutual HMAC engine completed pairing against a real local TLS/HTTP
  reference CEM. Requests/responses were validated against the tagged official
  OpenAPI schemas, not a custom code-to-token shortcut. Learned credentials
  then passed session initiation/token rotation and explicit protocol unpair.
- Wrong code, wrong leaf, wrong role, API mismatch, timeout, failed finalization,
  bounds, LAN and WAN HMAC input selection were exercised.
- Actual cooperative pairing owner was tested with deterministic network/TLS
  providers: exact 13-key public status, ownership, no secret in report, 5-second
  polling hint, no-write replays, normative prepare/cancel and reboot interruption.
- The real bounded receipt backend passed 100 interrupted-write cut points.
  Endpoint adoption/reboot, long learned token, rotation retention, tombstone
  erasure and legacy portal digest/report compatibility passed.
- TLS adapter policy tests cover strict/provisional phases, invalid root,
  simulated signature-verification failure and leaf replacement. These use
  controlled wolfSSL providers; they are not on-device X.509 qualification.
- Existing HTTPS, S2 lifecycle/session coordinator, logging recovery/stream and
  legacy CSV tests pass. Actual C Connect-mode messages exchanged over local
  TLS/HTTPS/WebSocket without redundant Handshake messages; physical control
  requests remained rejected.
- All changed firmware translation units compiled with XC32 4.60 for SAME54;
  complete standalone image linked using the existing unchanged vendor objects.
  This is not a fresh rebuild of every vendor source. Local XC32 lacks PRO
  size optimization, so this verification does not rely on `-Os`.

Final standalone link: **565,479 bytes program**, **90,278 bytes static data**;
heap reserve remains **160,000 bytes**, minimum configured stack **8,192 bytes**.
The linker reports an 11,784-byte stack region including the remaining margin.
This is a tight RAM budget; no extra full HTTPS workspace was allocated for pairing.
A Clean and Build in MPLAB and a physical SAME54 run with logging, cable loss,
reboot, pairing, OFF/ON and unpair are still required. Neither bootloader-offset
image (0x40000/0x60000), SEE retention through bootloader updates, peak runtime
heap/stack nor an independent commercial CEM has been qualified in this task.
No general production/conformance certification is claimed.

### Local CEM test tool

Double-click `Start S2 Server.cmd` in the firmware project for normal bench use.
The launcher starts genuine LAN pairing automatically, generates and displays a
fresh 8-character code valid for five minutes (until successful pairing), and
shows the pairing URL and local IPv4 route choices. It listens on all local IPv4
adapters without a prompt; `launch.py --ip <PC-IPv4>` restricts it to one adapter.
Existing identity, certificates and rotated tokens are retained; no firmware
header is edited and no rebuild is needed when the PC IP changes. To obtain a
fresh code after expiry, stop and reopen the launcher. No code is saved to disk.

For manual command-line use the PC reference server also supports pairing:

```powershell
python tools/s2_comm_test/server.py serve --bind <PC-IPv4> --pairing
```

It securely prompts for a temporary CEM code (not echoed/logged), valid twenty
minutes for bench testing. Enter that same code in the portal after inspection/preparation. Use
`https://<configured-test-DNS-name>:8443/pairing/` and the PC IPv4 route override;
port must match the bench config. It serves the full certificate chain including
the root. Existing lab identity files are reused, no production CA is imported.
Manual `server.py serve` without `--pairing` remains a previously provisioned
session-test server; the one-click launcher always enables pairing. The test code/server are external tools, not firmware sources.

Reproduce tests with Python dependencies from tools/s2_comm_test/requirements.txt
plus PyYAML for normative schema tests, and a host C compiler:

```powershell
python tests/s2_pairing/run_tests.py --cc <compiler>
python tests/s2_messages/run_tests.py --connect --cc <compiler>
```


---

# Legacy endpoint import and unchanged CSV contract version 3

Retained legacy import/CSV reference, verified 25 November 2026. The v4 section
above supersedes the manual provisioning UI. Portal project: Tulip Website. C030-C035 commissioning/activation grouping is unchanged.
No hardware has been flashed or deployed. Physical control remains disabled /
NOT_CONTROLABLE; this implements connection provisioning, not FRBC actuation.

## Configurable CEM endpoint payload

Send an endpoint-only settings response. settings_updates must be an empty array;
no numeric updates may share this response. This keeps application atomic within
one journal rather than falsely promising a transaction across EEPROM journals.

```json
{
 "settings_updates": [],
 "s2_connection": {
  "schema": 1,
  "request_id": "00112233-4455-4677-8899-aabbccddeeff",
  "host": "cem.example.local",
  "port": 8443,
  "api_path": "/v1",
  "ipv4_override": "192.168.0.50",
  "client_node_id": "11111111-1111-4111-8111-111111111111",
  "server_node_id": "22222222-2222-4222-8222-222222222222",
  "initial_access_token": "BASE64_OF_EXACTLY_32_RANDOM_BYTES",
  "ca_der_base64": "BASE64_OF_PROVISIONED_CA_DER",
  "reset_pairing": false
 }
}
```

Example placeholders for CA/token must be replaced; they are not valid credentials.
All eleven keys are required, no additional/duplicate keys. schema and port are
JSON integers; reset_pairing is a JSON boolean; all other fields are JSON strings.
request_id/client_node_id/server_node_id are lowercase canonical UUID strings,
36 characters, nonzero. host is a lowercase DNS certificate identity, 1-63 ASCII
characters, with valid labels <=63 and at least one letter. Bare numeric IPv4,
IPv6, URLs, wildcard, trailing dot, userinfo, query and fragment are not hostnames.
port is 1-65535. api_path is 3-47 ASCII characters, starts with '/', ends '/v1',
uses only letters/digits/'/'/'-'/'_' /'.', and contains no '..' or '//'.
ipv4_override is either empty (DNS resolution) or canonical dotted IPv4 without
leading zeroes; reject zero, loopback, link-local, multicast and any address
ending in .255 (this profile uses a deliberately strict broadcast exclusion).
This override changes routing ONLY. TLS SNI, certificate name checks, HTTPS Host,
and authenticated returned WebSocket same-origin checks still use host/port.
IP-only certificates/IPv6 routing are not supported in this profile: if the UI
lets an installer choose an IP, it must additionally collect the DNS certificate
identity. Do not silently disable verification for an IP address.

initial_access_token is canonical standard Base64 of exactly 32 bytes (44 chars).
It is a CEM-issued already-paired bootstrap access token, not an arbitrary short
pairing PIN. Both node UUIDs must come from that pairing. This legacy import has no short-code exchange: use v4 above for actual pairing.
The legacy CA input is one provisioned DER trust certificate,
64-448 decoded bytes (maximum 600 Base64 characters). It must parse as trust in
the installed wolfSSL stack. No TOFU, plaintext, insecure mode, or bench CA
fallback is allowed. This size generally requires a compact CA certificate;
larger chains/RSA CA certificates are explicitly rejected, not truncated.
The portal must validate sizes, encrypt secrets at rest, mask existing values,
never log the access token, and send the full effective object on every retry.

## Identity, retry and pairing reset

Use a fresh request_id for each operator change. Retry the SAME request_id and
identical effective payload until confirmed. Reusing an applied request_id with
any different content (including secrets/reset_pairing) is rejected. Replays do
not rewrite EEPROM, restart sessions or reset rotated tokens. A new ID with
identical endpoint/trust/bootstrap and reset_pairing=false preserves pairing.
Changed endpoint, route, trust, node IDs or bootstrap token always creates a new
pairing epoch; reset_pairing=true explicitly creates a new epoch even for the
same material. New epochs never use tokens from a previous CEM. Each changed
request stops the old local session before new credentials/session use.
Disable retains connection settings and pairing. Commissioning is unchanged.

Storage uses two bounded endpoint records of 716 bytes at [304,1020) and
[3072,3788), 1432 additional logical bytes. Existing installation records and
token reservations remain unmoved. This leaves 420 logical bytes outside current
reservations; expanding trust/endpoint sizes requires an explicit layout review.
Records contain CRC/commit/generation, request ID, DNS/route/path, both node IDs,
raw bootstrap bytes, CA DER, public SHA256 digest and pairing-epoch/seed state.
Secrets are plaintext in device EEPROM as with existing tokens; portal encryption
is separate. No secret is reported. Tokens are seeded once per pairing epoch,
with a durable seed-complete state; retries/reboot preserve rotated tokens.
Corrupt already-seeded credentials block rather than repeatedly bootstrapping;
a new explicit reset request is required to authorize replacement.

## Version 3 applied report profile s2-v3-legacy472

472 legacy words unchanged, followed by exactly 37 words, total 509 nonempty
CSV words. Require schema=3 at absolute index 472 plus exact count/profile and
valid ranges. The activation minimum remains the USER PRODUCT CONTRACT V2.0.24
(accept 2-0-24 and 2.0.24); next release V2.1.1. Do not add a prior capability
report requirement before sending activation. Versioned applied reports are
still required before marking activation/endpoint saved. Unsupported older
reports remain unknown/pending; do not infer saved state from delivery.

Relative indices 0-10 retain v2 meanings, except index 0 is now 3:
0 schema; 1 litres; 2 thermal100W; 3 phases; 4 flags; 5/6 generation low/high;
7 installation result; 8 persisted enabled; 9 owner supported; 10 runtime.
Additional fields:
- 11 (absolute 483): endpoint storage status: 0 absent, 1 valid, 2 invalid, 3 IO error.
- 12-19 (absolute 484-491): request UUID raw 16 bytes, grouped as eight LITTLE-ENDIAN
  uint16 words. UUID '00112233-...' starts bytes 00 11 22 33 => words 4352,13090,... .
- 20-35 (absolute 492-507): public SHA256 digest raw 32 bytes, grouped as sixteen
  LITTLE-ENDIAN uint16 words.
- 36 (absolute 508): pairing credential readiness: 0 no endpoint, 1 seeded/validated
  token journal ready, 2 pending seed/validation, 3 blocked/storage error.

Endpoint confirmation requires endpoint status=1, matching request UUID and
matching public digest; pairing readiness=1 confirms credential initialization
independently of enabled/connected state. It does not mean CEM authentication
succeeded; use runtime for that. No endpoint but enabled intent is retained means
runtime blocked until valid connection parameters are provisioned. There is no
implicit build-time bench endpoint fallback in the configurable profile.

Public digest is SHA256 of this exact UTF-8/ASCII text, including final newline:
's2-connection-v1\n' + host + '\n' + decimal port + '\n' + api_path + '\n' +
normalized ipv4_override (or empty) + '\n' + client_node_id + '\n' +
server_node_id + '\n' + canonical Base64 ca_der + '\n'.
It deliberately excludes initial_access_token and reset_pairing; immutable
request_id equality confirms the complete private request was applied. Pairing
binding privately includes the digest, bootstrap bytes and pairing epoch.
Reports never include the bootstrap, rotated access tokens, or their hashes.


## Existing numeric commissioning and activation retained

C030 is litres 0-65534; C031 is estimated THERMAL output in 100 W, 0-65534;
C032 phases 0/1/3; C033 flags 0-3 (bit0 volume valid, bit1 output valid);
C034 commit must be 1; C035 enabled is 0/1. All values/addresses are JSON strings.
Commissioning flags require positive corresponding volume/output when set.
All C030-C034 exactly once apply commissioning and preserve activation; C035
alone toggles activation and retains commissioning; all six commit both. Reject
partial/duplicate groups and reserved C036-C03F. Maximum 50 numeric updates.
Disable does not clear connection parameters, pairing, commissioning or tokens.
Clearing commissioning does not disable communication unless C035=0 is explicit.

The first 472 CSV positions and v2 meanings at relative positions 1-10 are unchanged.
Those positions are: litres, thermal100W, phases, flags, installation generation
low/high, installation result (0 empty/1 valid/2 invalid/3 IO error), persisted
enabled, compiled-owner support 0/1, and runtime. Runtime: 0 disabled, 1 waiting,
2 communicating (WebSocket open, positive handshake/details acknowledged and
NOT_CONTROLABLE selected), 3 blocked, 4 compiled-out/unavailable. Persisted ON is
not proof of connectivity. Reports snapshot values before streaming. Installation
confirmation requires result=1 and matching fields; an empty or IO-error report
must not overwrite a pending operator request with placeholder zeros.

Previous report profile s2-v2-legacy472 has schema=2 at position 472 and 483 total
numeric words. Earlier s2-v1-legacy472 has 472 words or 480 with schema=1 at 472.
Keep their parsers separate; do not mark endpoint provisioning confirmed from
those older reports. Do not infer schema from length alone. Per the user's
product contract, portal activation eligibility remains firmware >= V2.0.24,
with both hyphen/dot version strings accepted; no prior capability report is
required before sending enable. Applied confirmation still needs the appropriate
versioned report. The current source release constant is V2.1.1 and was not
changed by this endpoint work.

## Lifecycle and provisioning readiness

The main loop checks endpoint/enable policy before progressing the S2 session.
A changed request ID stops the previous local session and clears transient
messages before preparing new credentials. New request IDs with unchanged
material and reset=false may restart communication, but do not reset tokens.
Exact retries neither restart the session nor write EEPROM. New epochs seed once
and durably mark seed-complete. Reboot validates that token binding and preserves
rotated credentials. A failed seed/save blocks with readiness=3 and retries are
rate-limited; already-seeded token corruption is not automatically reset. An
explicit new reset request authorizes replacement. CEM-issued bootstrap material
must still be valid at that CEM; resetting the device does not reset the server.

Credential preparation is independent of the communication switch in supported
builds. An endpoint can therefore become pairing-ready while OFF; actual sessions
require persisted ON. If the owner is compiled out, endpoint storage still works,
but readiness can remain pending and runtime reports unavailable. No connection
parameters means no implicit bench fallback: enabled intent remains saved but
runtime is blocked. Existing build-time s2_comm_test_local.h values/launcher IP
updates no longer configure this owner. Use v4 pairing for normal commissioning;
this endpoint object is retained only for legacy integrations.
The pre-existing RSA bench CA can exceed the 448-byte cap; it must not be silently
accepted, truncated or reused as default trust. Use a compact supported CA from
the intended CEM/test fixture. IP-only SAN certificates, IPv6 and short-PIN pairing
are explicit unsupported cases; DNS identity plus IPv4 route and already-paired
UUID/bootstrap credentials are the supported path.

Old installation records (internal schema 0x5301) load with enablement OFF;
0x5302 records preserve it. These still occupy [256,304), and their offsets are
unchanged. New endpoint records use an independent schema/CRC/commit journal;
no startup defaults are written. Existing token records remain at 1024/2048.
Downgrade/bootloader preservation is not guaranteed by host tests. If EEPROM is
erased, resynchronize settings and pairing. Logical alternating slots do not
prove physical isolation during SmartEEPROM reallocation; qualify brownout/power
cuts and both bootloader offsets before field rollout.

## Implementation files and validation results

New firmware files, registered in the local MPLAB project:
- src/files/s2/s2_connection.c and s2_connection.h: bounded JSON, canonical public
  digest, record encoding, request immutability, epoch selection and journal.
- src/files/s2/s2_connection_same54.c and s2_connection_same54.h: bounded hardware
  backend, actual wolfSSL CA parsing/SHA256 provider and token preparation/reporting.
Existing logging parser/reporting, S2 owner and token journal integrate them.
The explicit new token provisioning API is used only for authenticated new
pairing epochs; ordinary token persistence still rejects foreign bindings.

Completed checks:
- Actual firmware endpoint parser accepts the independent Tulip Website fixture
  tests/Fixtures/cem-connection.json; a public/synthetic copy is stored in firmware
  tests/s2_connection/portal_fixture.json. The 322-byte public CA fits the bound.
- Firmware public digest matches the independently computed portal digest:
  cae4196b9a1bb478b5622a3cd4a090baf3e80173389881006fcc6810abef768f.
- All 26 endpoint report words independently match little-endian UUID/digest
  encoding and readiness from that fixture.
- Endpoint core: validation limits, public SHA256 versus independent Python,
  immutable request IDs, no-op writes, epoch resets and every interrupted journal
  write position exercised.
- Actual hardware facade with simulated NVM: reboot/retry retain rotated tokens,
  destination/reset epochs never use old-CEM credentials, seeded corruption
  blocks, explicit reset recovers, readiness is independent of activation, and
  writes stay out of legacy settings/installation journals.
- Cross-CEM token provisioning: each possible interrupted write tested; loading
  the new scope never returns old-CEM credentials.
- Numeric installation persistence (including compiled-out support), actual owner
  stop/re-arm ordering, endpoint-only logging interception, legacy CSV ordering,
  token backend faults, TLS verification gates, coordinator/session recovery and
  logging recovery tests pass.
- XC32 changed-source compilation, disabled-owner compilation and full SAME54
  firmware linking pass. Existing vendor/legacy warnings are not treated as new
  source changes. No physical deployment/flash performed.

Remaining acceptance: real CEM CA/host authentication, initial server pairing,
end-to-end portal GET/POST and readiness transitions, disable/re-enable, actual
EEPROM persistence after power loss and bootloader update, and overnight logging
coexistence. Host CA trust callbacks are provider substitutes in hardware tests;
actual target uses wolfSSL trust parsing and full TLS verification. Link success
is not a claim of tested real-hardware TLS interoperability.

## Reconnection correction — 26 November 2026

With persisted S2 ON, transient session failures retry indefinitely with a
60-second maximum delay. The former five-failure blocking threshold was removed.
Message exchange failures also restart the owner after 60 seconds. Pairing is
retained across CEM/PC restart; no new code is needed for a completed relation.
OFF cancels recovery. Security/configuration/storage failures remain explicit
blocks. Reconnection tests cover 40 failed attempts followed by success.
