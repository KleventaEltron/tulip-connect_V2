# Tulip Connect S2 interface

**Communication, configuration and target capabilities**  
Document revision: 0.1 | Date: 13 November 2026  
Product: Tulip Connect V2, ATSAME54P20A  
Status: interface design and implementation evidence; not a certification report.

> Reading this document: sections 1â€“7 describe the intended complete Tulip S2
> interface. They are a target specification, not a declaration that every feature
> is available in today's firmware. Section 8 identifies the implemented subset
> and the evidence available today. Any external product statement must retain
> that distinction. Full implementation means the declared Tulip profile; it does
> not mean every optional S2 control model or compatibility with every CEM.

## 1. Purpose and supported system

The Tulip S2 interface connects a building energy management system to the energy
flexibility of a heat pump and its thermal buffer. An energy manager can use the
interface to coordinate heat production with other building loads, available
solar generation or an energy strategy. Tariff optimisation and whole-building
scheduling belong to the external energy manager; Tulip exposes the available
resource behaviour and enforces the equipment's local limits.

Tulip acts as the **Resource Manager (RM)**. The external energy management system
acts as the **Customer Energy Manager (CEM)**. One heat pump/buffer installation is
represented as one resource. Where Tulip controls a cascade, slave heat pumps
follow the master through the existing Tulip control architecture. The S2 interface
does not expose each slave as an independently controllable resource.

The target control profile is **Fill Rate Based Control (FRBC)**. It represents
heat production as filling thermal storage, subject to limits and ongoing demand.
FRBC remains a design choice pending confirmation of the buffer model, available
measurements and interoperability requirements with the selected CEM. An S2
connection can also operate without external control using `NOT_CONTROLABLE`.

## 2. Protocol baseline and communication roles

The implementation baseline is S2 Connect **1.0.0**, the selected HTTPS **/v1**
connection API and S2 JSON message profile **v1.0.0**. These are separate version
identifiers. Future releases must document their negotiated profile and supported
API rather than describe themselves only as using the latest protocol.

S2 separates its resource/energy roles from network client/server roles. In this
Tulip design, **Tulip initiates the HTTPS and WebSocket connections as client**;
the configured CEM endpoint is the communication server. Once the WebSocket is
established, either side can send messages without waiting for a polling request.
This does not provide an inbound S2 server on the Tulip controller.

The current transport uses Ethernet, IPv4, TCP, TLS 1.2, HTTPS session establishment
and secure WebSocket (WSS) JSON exchange. The destination port comes from the
configured endpoint; port 8443 is a laboratory choice, not a universal S2 port.
The production network policy must permit outbound access to the chosen CEM and
its required name/time services.

The protocol references are the [S2 specification overview](https://docs.s2standard.org/docs/specs/),
[S2 Connect 1.0.0 specification](https://docs.s2standard.org/s2-connect/1.0.0/discovery-pairing-authentication/)
and [official S2 JSON schemas](https://github.com/flexiblepower/s2-json).
These references define the protocol; the capability matrix below defines Tulip's
present implementation scope.

## 3. Connection architecture and lifecycle

```mermaid
flowchart LR
    CEM[External CEM / communication server] <-->|HTTPS setup and WSS JSON| S2[Tulip S2 session and message layer]
    S2 --> Adapter[Target resource / control adapter]
    Adapter --> Control[Existing Tulip control and protection logic]
    Control --> Plant[Heat pump + buffer / cascade]
    Net[Shared network manager and TCP/IP stack] --> S2
    Net --> Log[Independent logging connection]
```

The resource/control adapter in this diagram is a **target component**. The present
bench message engine has no connection to pump setters or actuators.

The connection proceeds as follows:

1. The network manager establishes network availability. S2 waits for an address
   and usable system time before starting certificate-validated communication.
2. Provisioning supplies the CEM endpoint, node identities, trusted certificate
   material and pairing credentials. The target product provides a controlled
   pairing/configuration workflow; the current test uses generated lab credentials.
3. Tulip resolves the configured hostname, or uses an explicitly provisioned IPv4
   route while retaining certificate verification against the hostname.
4. Tulip opens a verified TLS connection and performs authenticated HTTPS session
   initiation. Access-token rotation is coordinated with durable credential storage.
5. The negotiated session supplies short-lived communication credentials and a
   WebSocket destination. Tulip validates the destination origin and opens WSS.
6. The peers exchange S2 handshake messages and establish the supported message
   profile. Tulip publishes its resource details and supported control types.
7. The CEM selects an advertised control type. In the target FRBC profile, Tulip
   publishes its model/status and receives instructions within that model.
8. On disconnection, Tulip releases its S2 connection and starts a fresh authenticated
   session according to its retry policy. It does not reuse a consumed communication
   token. A blocked authentication, storage or configuration condition requires
   resolution rather than an insecure fallback.

Logging and S2 own independent connections and buffers. The network manager owns
shared stack startup and network-loss notification. They still share controller
memory, network hardware, DNS and bandwidth; independent sockets do not guarantee
complete fault isolation from shared resource failures.

## 4. Installation and configuration

Different customers can use different CEM products. Tulip therefore needs a
per-installation endpoint and trust configuration; it does not infer the correct
CEM from the customer's IP subnet or connect to one fixed manufacturer server.
Compatibility depends on the CEM's supported connection role, S2 version and
control profile. No commercial CEM compatibility list is established yet.

| Configuration item | Meaning | Current entry point / target provision |
| --- | --- | --- |
| S2 enabled | Authorises connection startup | Explicit application configuration; final installer UI pending |
| CEM API base | HTTPS hostname, port and selected /v1 base | `APP_S2_SESSION_CONFIG.apiBase` |
| RM node identity | Stable UUID for this Tulip resource | `clientNodeId` |
| CEM node identity | Paired external node UUID | `serverNodeId` |
| Certificate trust | DER trust anchor supplied through trusted provisioning | `caDer`, `caLength` |
| Access credentials | Pairing-bound rotating tokens | Initialised `S2_TOKEN_STORE`; never plain UART output |
| Optional IPv4 route | Overrides DNS routing without bypassing hostname checks | `ipv4Override`; zero uses DNS |
| Resource model | Buffer, heat-production capabilities and operating limits | Target resource adapter; not implemented |
| Control permission | Whether external flexibility requests are allowed | Target product setting; not implemented |
| Heartbeat timing | Probe and matching-response deadlines | Transport API; defaults below |

The current low-level application API is `APP_S2_SESSION_Configure`. It expects
already paired identities and credentials; it is **not** a pairing UI. Automatic
LAN discovery, mDNS/DNS-SD, API-index discovery, installer pairing and user-driven
unpairing remain separate production work. No unimplemented display menu,
Modbus register or EEPROM setting should be inferred from this table.

For the current hardware demonstration:

1. Prepare the PC CEM using [communication-bench-test.md](communication-bench-test.md).
2. Use the generated local configuration/header and enable the bench build flag
   `TULIP_S2_COMM_TEST_ENABLE`. Clean and Build with the intended bootloader layout.
3. Run `python tools/s2_comm_test/server.py serve --bind 192.168.0.106` on the test
   PC, replacing the address if necessary. Keep the PC awake and the port reachable.
4. Start the controller with working Ethernet and time synchronisation. Confirm
   independent PASS output on both controller and PC.
5. If reprogramming erased controller EEPROM, stop the server and use its
   `reset-device` command to resynchronise the lab initial token before restarting.
   Preserve token state during ordinary restarts where EEPROM is retained.

These are laboratory instructions. Generated lab certificates, initial tokens and
the simulated resource must not be presented as a production commissioning flow.
The repository's current bench flag is enabled for testing; check the actual build
configuration before distributing any firmware.

## 5. Target operational capabilities

The following capabilities describe the **complete intended Tulip profile**.
They are requirements for subsequent implementation and verification.

| Function | Intended behaviour |
| --- | --- |
| Resource identification | Advertise the installation identity and supported interface capabilities |
| Measurements | Publish real electrical power where available, with timestamp, units, measurement scope and validity |
| Thermal flexibility | Describe usable buffer storage and heat-production options through the chosen FRBC model |
| Status updates | Publish current storage/operating status and changes affecting available flexibility |
| Control selection | Accept only an advertised and currently available control type |
| Instructions | Validate identity, content, timing and operating constraints before passing an accepted request to local control |
| Feedback | Return protocol-defined reception/error responses and applicable operational status |
| Unavailable resource | Withdraw or limit external flexibility when equipment conditions prevent it |
| External control disabled | Retain communication where appropriate and reject unavailable control requests |
| Connection loss | Apply an explicitly defined local fallback and re-establish a secure session |

A reception acknowledgement confirms message handling at the protocol level. It
must not be interpreted as proof that a compressor has started or requested heat
has been delivered. Execution and equipment state require the corresponding
operational feedback and actual device measurements.

The thermal model must define the buffer's usable range, sensor quality, storage
estimate, heat demand assumptions, actuator options, constraints and update rules.
It must also define whether an electrical measurement covers the master only or
the complete cascade and auxiliaries. No synthetic, missing or stale measurement
may be labelled as a valid real whole-installation measurement.

## 6. Control authority and fallback requirements

The target control integration keeps Tulip's local protections authoritative.
External requests must pass the existing control logic rather than write directly
to pump, valve, relay or Modbus outputs. The adapter must account for operating
mode, temperature limits, compressor timing, faults, defrosting and antifreeze.
The exact arbitration rules and FRBC mappings require design and hardware tests;
this document does not claim those protections have already been integrated with S2.

Communication loss must not leave an indefinite external override. Before enabling
physical control, define instruction expiry, cancellation, reconnect behaviour,
external-control opt-out and the return to autonomous heating. Recovery must not
blindly replay instructions from an old session. The current bench cannot exercise
these behaviours because it does not accept physical-control instructions.

## 7. Security, storage and connection supervision

Implemented transport checks include explicit certificate trust and hostname
verification before application traffic. A valid clock is required; unavailable
time does not enable insecure TLS. Temporary communication credentials are not
reused for reconnect. Token rotation uses a pairing-bound journal designed to
retain a recoverable old or new credential snapshot. Physical power-cut behaviour
and bootloader preservation of credential storage still require qualification.

Two 1024-byte logical SmartEEPROM ranges, [1024, 2048) and [2048, 3072), are reserved
for the token journal; each record currently occupies 568 bytes within its range.
This is the current reservation, not a recommendation to consume all remaining
settings space. Future settings and storage growth need an explicit capacity review.

WebSocket supervision sends a Ping 30 seconds after opening or after the last
matching Pong. It waits up to 15 seconds after the full Ping is handed to TLS for
an identical Pong payload. Unrelated traffic does not acknowledge a probe. CEM
Pings are answered automatically. These are Tulip policy defaults, not a universal
S2 response deadline. See [heartbeat.md](heartbeat.md) for details and tests.

The coordinator uses bounded backoff and enters BLOCKED after five consecutive
failed connection attempts. An observed open channel resets that failure budget.
Therefore recovery is not a promise of infinite retries for every error condition.
Provisioning, token storage and certificate errors must be visible to the operator.
Secrets must remain out of routine console logs and exported evidence bundles.

## 8. Present implementation and evidence

Status as of 13 November 2026:

| Capability | Current status | Evidence / limit |
| --- | --- | --- |
| Shared network ownership; independent S2/logging sockets | Implemented | Host tests and user hardware runs; shared-resource limits remain |
| Verified TLS, HTTPS session initiation and token rotation | Implemented | Automated tests plus successful bench communication on SAME54 |
| WebSocket framing and bidirectional S2 JSON | Demonstrated on hardware | Controller and dummy CEM each reported communication PASS |
| Handshake and correlated ReceptionStatus | Demonstrated for diagnostic subset | Pinned-schema host integration test and user-supplied UART/PC output |
| ResourceManagerDetails | Demonstrated with simulated resource | Advertises NOT_CONTROLABLE only |
| PowerMeasurement | Demonstrated with synthetic sample | One simulated 0 W value; no real heat-pump measurement mapping |
| Unsupported FRBC selection rejection | Demonstrated | Negative test rejects unsupported selection; no FRBC execution |
| Heartbeat correlation and silent-peer detection | Implemented; host-tested | XC32 compile/link passed; sustained hardware validation pending |
| Ethernet recovery | Observed in bench testing | Not yet qualified as long-duration production reliability |
| Durable token backend | Implemented, exercised in bench | Power-cut/reallocation and field bootloader preservation pending |
| Discovery, end-user pairing and production configuration | Incomplete | Bench uses pre-provisioned credentials and explicit endpoint |
| Real resource and measurement adapter | Planned | Current diagnostic engine is isolated from pump state |
| FRBC model, instruction handling and physical control | Planned | No physical S2 control implemented |
| Third-party interoperability / formal certification | Not established | Local fixture and schema validation do not establish certification |

The overnight run does not establish continuous successful operation: the PC went
to sleep, S2 disconnected earlier, and logging later repeatedly timed out waiting
for DNS. A logging DNS recovery correction has been implemented and host/target
checks passed; a new hardware overnight run remains necessary. No uninterrupted
12-hour communication claim is supported by the evidence presently available.

### Evidence package for a demonstrable build

Record the firmware version and Git commit, compiler/configuration, application
origin/bootloader variant, board identity, date, CEM build/version and configuration.
Store timestamped UART and PC logs from the same run, including both PASS messages,
repeat heartbeat responses and disconnect/reconnect events. Attach test results
and, where needed, a credential-redacted network capture or decoded endpoint log.
Keep a pass/fail record against each claimed capability and preserve observed
failures. A screenshot is useful supporting evidence but does not establish all
protocol semantics, reliability or conformance.

Before claiming production FRBC support, add evidence for real measurements,
model correctness, permitted/rejected instructions, execution feedback, local
protection priority, fallback, restart persistence, power-cut recovery, prolonged
logging/S2 coexistence and the selected third-party CEM interoperability tests.

### Statement supported by current evidence

> Tulip Connect V2 contains an S2 communication implementation using authenticated
> HTTPS session establishment and secure WebSocket messaging. Bidirectional S2
> communication has been demonstrated on SAME54 hardware with a local test CEM,
> including handshake, correlated responses, simulated resource information and
> a synthetic power measurement. The demonstrated resource is NOT_CONTROLABLE.
> Real heat-pump flexibility modelling and FRBC physical control are planned and
> are not included in this demonstrated capability.

## 9. Implementation references

| Responsibility | Source / documentation |
| --- | --- |
| Shared connection availability | `src/files/network_manager.c/.h`; [network-manager.md](network-manager.md) |
| S2 application channel | `src/app_s2_tasks.c/.h`; [application-task.md](application-task.md) |
| Session lifecycle and retry | `src/app_s2_session_tasks.c/.h`; [session-coordinator.md](session-coordinator.md) |
| Secure socket and TLS | `src/files/s2/s2_tls.c/.h`; [tls-adapter.md](tls-adapter.md) |
| HTTPS and authenticated setup | `src/files/s2/s2_https.c/.h`, `s2_session.c/.h`; [session-initiation.md](session-initiation.md) |
| WebSocket transport and probes | `src/files/s2/s2_transport.c/.h`, `s2_ws.c/.h`; [heartbeat.md](heartbeat.md) |
| Durable credential storage | `src/files/s2/s2_token_store.c/.h`, `s2_token_store_same54.c/.h`; [token-store-same54.md](token-store-same54.md) |
| Simulated diagnostic messages | `src/files/s2/s2_test_messages.c/.h`, `src/app_s2_comm_test.c/.h` |
| Local CEM fixture | `tools/s2_comm_test/server.py`; [communication-bench-test.md](communication-bench-test.md) |
| Message-schema provenance | `tests/s2_messages/spec/UPSTREAM.json`; pinned S2 JSON commit `02772ed39752fba210f87b80e969a0be4ffd6e90` |

Some component documents describe the historical step at which they were added.
Use this dated overview and current code to assess the integrated capability;
update this matrix and attach build-specific evidence before issuing a release
capability statement.


## Identity implementation update 23 November 2026

The hardware communication fixture now publishes real controller metadata in
ResourceManagerDetails using EUI-64-derived resource_id/serial and the existing
firmware version. The simulated identity in the earlier dated matrix is superseded
for this field only. Schema-validated host TLS/HTTPS/WSS exchange and XC32/full link
passed; board validation is pending. The measurement remains synthetic 0 W and the
resource remains NOT_CONTROLABLE. Real measurements, FRBC modelling and physical
control are unchanged and still pending. See communication-bench-test.md.


### Meter integration update — 24 November 2026

The hardware bench no longer generates a synthetic zero-power sample. It can
publish fresh master outdoor-unit electrical input power from the existing
0x03BE/0x03BF Modbus register cache. The DLT645 path remains unchanged.
Power reporting requires explicitly verified single-phase installation
configuration; the default unknown configuration and three-phase installations
withhold power. No balanced load is assumed. This meter does not represent total
cascade or auxiliary consumption. Communication PASS is independent of meter
availability. See `communication-bench-test.md` for configuration, validity,
freshness and hardware checks. FRBC and physical heat-pump control remain pending.


### Read-only thermal model update — 24 November 2026

An internal FRBC thermal shadow now observes completed heating-buffer sensor
conversions. With explicit effective volume and useful temperature limits it
calculates approximate usable capacity, stored energy, headroom and bounded
fill level. Missing parameters default to unconfigured; invalid/stale sensor
samples do not produce usable storage calculations. UART diagnostics expose
this local model. No model settings change pump setpoints or safety limits.

This is the thermal-storage foundation, not FRBC wire-profile support. The CEM
still sees NOT_CONTROLABLE; FRBC selection remains rejected. Actuator models,
thermal rates, forecasts, protocol descriptions and physical control remain
pending. See `communication-bench-test.md` for exact configuration and limits.


### Existing heating-band integration — 24 November 2026

The thermal shadow now derives temperature bounds from active normal buffer
heating: setpoint minus the existing restart differential, through setpoint plus
1 degree Celsius (the buffer stop threshold currently implemented by Tulip).
Independent minimum/maximum portal settings are no longer required for this
model. Fixed and heating-curve targets are supported. Other modes or unavailable
inputs withhold the band; volume is still required and portal/EEPROM persistence
remains pending. The accessor is read-only and changes no pump-control behaviour.


### Connect installation configuration — 24 November 2026

The Connect side now stages, validates, persists and reports portal-supplied
buffer volume, estimated thermal output, phase configuration and validity flags.
The model consumes persisted values without reprogramming; the separate portal
implementation is pending. Storage reserves 48 logical EEPROM bytes. The portal
contract is in `portal-installation-settings.md`. Independent buffer temperature
settings are not introduced. Physical control and FRBC wire-profile support
remain disabled/pending.


### Persistent communication enablement 25 November 2026

C035 explicitly persists communication enablement, separate from commissioning
validity flags. Default OFF for blank/legacy records. OFF tears down local session
ownership while retaining commissioning and pairing. The current applied report
is schema 2, profile s2-v2-legacy472, with saved intent, build support and runtime
reported separately. See portal-installation-settings.md. Earlier schema 1/eight
word report statements are historical. Physical control remains NOT_CONTROLABLE.


### Persisted CEM provisioning 25 November 2026

An authenticated endpoint-only settings response can persist DNS identity,
port/API path, IPv4 route override, paired node UUIDs, bootstrap access token and
compact DER CA. Endpoint/pairing epochs bind tokens to the provisioned identity;
retries preserve rotated tokens and changing destination stops the old session.
No bench CA fallback or insecure TLS is used. Report profile is now schema 3,
s2-v3-legacy472, 509 words total, with request ID/public digest and independent
credential readiness. Physical actuation remains disabled. Exact limits and
remaining hardware validation are in portal-installation-settings.md.
