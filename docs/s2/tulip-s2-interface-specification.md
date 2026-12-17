# Tulip Connect V2 — S2 communication and control interface

**Functional interface specification**  
Revision 1.0 · 16 November 2026  
Product: Tulip Connect V2, heat-pump and thermal-buffer controller

## Document purpose

This document defines how the completed Tulip S2 interface is intended to connect,
communicate and control the installation. It describes the target product behaviour
for technical assessment. It is a design specification, not a declaration of
completed validation or certification. “Shall” identifies a required behaviour of
the intended interface. Examples use fictional endpoints and contain no credentials.

## 1. System purpose and scope

The interface shall allow an external building energy manager to coordinate the
energy consumption of a Tulip-controlled heat-pump installation. It shall expose
thermal flexibility, communicate operating information and accept compatible
control instructions within the installation's permitted limits.

The external manager can use that flexibility to coordinate heating with other
loads, solar production or an electricity-price strategy. Such optimisation belongs
to the external manager. Tulip shall decide which equipment behaviour is currently
available and translate valid requests into its local control system.

The interface covers a heat pump with a thermal buffer. A cascade shall be
represented as one resource: the Tulip master coordinates the slave units through
its existing control architecture. The CEM shall not independently command each
slave through separate S2 resources in this profile.

## 2. Roles and protocol profile

| Element | Intended profile |
| --- | --- |
| Tulip energy role | Resource Manager (RM) |
| External system energy role | Customer Energy Manager (CEM) |
| Connection initiator | Tulip, acting as HTTPS/WebSocket client |
| Communication server | Customer-specific CEM endpoint |
| Network | Ethernet, IPv4 and TCP/IP |
| Secure transport baseline | TLS 1.2 with certificate and hostname validation |
| Session protocol baseline | S2 Connect 1.0.0; selected /v1 connection API |
| S2 message baseline | S2 JSON v1.0.0 |
| Application channel | Secure WebSocket (WSS), bidirectional JSON messages |
| Selected flexibility model | Fill Rate Based Control (FRBC), subject to final model definition |
| No external control | NOT_CONTROLABLE |

The S2 energy role is independent of the TCP client/server role. Although Tulip
opens the connection, the CEM can send instructions over the established channel.
The design does not require a public inbound control port on the Tulip controller.
No additional PEBC, OMBC or other optional S2 control profile is included by
implication; supported control types shall be explicitly advertised.

## 3. Network connection and endpoints

Each installation shall have a configured CEM service address. Tulip shall not
assume that every customer uses the same energy-management provider. An endpoint
may be located on the customer's LAN or hosted remotely, provided the required
connection profile, trust and network reachability are available.

The installation network shall permit outbound TCP communication to the selected
CEM hostname and port. It shall also provide the configured DNS and usable time
services. Accurate UTC is needed for certificate checks and timestamped messages.
The system shall not disable certificate validation when the clock is unavailable.

Let `{apiBase}` be the selected connection API base, for example
`https://cem.example.com:443/s2/v1`. The path prefix and port belong to the
installation/provider configuration. They are not fixed Tulip service addresses.

| Endpoint or operation | Direction | Purpose |
| --- | --- | --- |
| Configured pairing service | Commissioning workflow ↔ pairing service | Establish authorised identities and credentials; exact service/UI integration to be selected |
| `POST {apiBase}/initiateSession` | Tulip → CEM server | Authenticate and request an S2 session |
| `POST {apiBase}/confirmAccessToken` | Tulip → CEM server | Confirm the rotated access credential and obtain communication details |
| Returned `websocketUrl` | Tulip → CEM server, then both directions | Establish WSS and carry S2 JSON messages |
| WebSocket Ping/Pong | Both directions | Supervise responsiveness of the established connection |

The WebSocket URL shall be taken from the authenticated session response, not
constructed from a permanently assumed `/s2` path. Tulip shall require WSS and
validate the returned destination against its approved origin policy. The baseline
policy requires the same hostname and effective port as the HTTPS session origin.
A different provider origin requires an explicit design/trust decision.

Local routing may use an explicitly provisioned IPv4 override. That override
shall change routing only: TLS shall still validate the configured hostname.
Automatic discovery and mDNS/DNS-SD are optional deployment work, not prerequisites
for the explicit-endpoint configuration described here.

## 4. Commissioning and configuration

The commissioning process shall associate the installation with one authorised
CEM and enable the selected external-control permission. It shall supply the
following information through an authenticated commissioning mechanism:

| Item | Required meaning |
| --- | --- |
| S2 enable state | Whether Tulip may establish the connection |
| CEM API base | HTTPS service hostname, optional port and selected API base |
| RM identity | Stable UUID identifying the Tulip resource |
| CEM identity | UUID identifying the authorised energy manager |
| Trust material | Approved CA/certificate trust information for that endpoint |
| Pairing credentials | Access credentials bound to the authorised RM/CEM association |
| Optional route | Explicit local IPv4 route if DNS routing is not used |
| External-control permission | Whether compatible instructions may influence operation |
| Installation model | Buffer parameters, sensors, operating capabilities and limits |

The exact installer menu, configuration registers, pairing user interface and
unpairing service integration remain product integration choices. This
specification does not assign fictional menu names, register numbers or pairing
HTTP paths. Those details shall be published in the commissioning manual for the
released configuration mechanism.

Commissioning shall verify network reachability, trusted time, endpoint trust,
identity binding and successful session establishment. External control shall
remain unavailable when the thermal model is missing, its inputs are invalid or
permission is disabled. Changing the paired CEM shall require an authorised
reconfiguration; it shall not silently reuse another pairing's credentials.

## 5. Authentication and session establishment

After network and time readiness, Tulip shall establish a certificate-validated
TLS connection to the configured CEM. It shall authenticate session requests with
the pairing-bound access token using an HTTPS Bearer credential.

An illustrative initiation request is:

```http
POST /s2/v1/initiateSession HTTP/1.1
Host: cem.example.com
Authorization: Bearer <access-token>
Content-Type: application/json
```

```json
{
  "clientNodeId": "11111111-1111-4111-8111-111111111111",
  "serverNodeId": "22222222-2222-4222-8222-222222222222",
  "supportedS2MessageVersions": ["v1.0.0"],
  "supportedCommunicationProtocols": ["WebSocket"]
}
```

The illustrative HTTP fragment omits automatically generated length/framing headers.
The exact request and response schemas are governed by the selected connection API.

The session process shall validate the selected message version and transport,
store the recoverable token-rotation state, and confirm the new access token.
After confirmation, Tulip shall use the returned WebSocket URL and short-lived
communication token to establish WSS. The WebSocket HTTP upgrade shall carry the
communication token as its Bearer credential.

Access tokens and communication tokens serve different purposes. Access tokens
shall support later authenticated sessions; communication tokens shall be used
only for the session setup that issued them. Reconnection shall obtain fresh
communication credentials. An established channel shall not be closed merely
because its original setup token subsequently expires.

Interrupted credential rotation shall retain a recoverable journal state. Invalid
storage or revoked pairing shall prevent unauthorised communication. Secrets
shall not be included in routine UART output or installation evidence exports.

## 6. Bidirectional message exchange

Once WSS is open, each side shall be able to send messages independently. The
channel shall carry UTF-8 JSON text with the selected S2 message structure.
TCP/TLS read boundaries shall not be treated as message boundaries: fragmented
WebSocket messages shall be assembled and validated before application handling.

The application sequence shall comprise:

1. Exchange handshake information and verify compatible protocol roles/version.
2. Publish Tulip resource details, identity and available control types.
3. Receive the CEM's control-type selection and validate that selection.
4. Publish the applicable resource model, measurements and operational status.
5. Receive and validate instructions for the selected control type.
6. Return reception/error feedback and publish relevant operational changes.

| Message or family | Direction | Function |
| --- | --- | --- |
| `Handshake`, `HandshakeResponse` | According to the negotiated session flow | Establish compatible application communication |
| `ResourceManagerDetails` | Tulip → CEM | Describe resource identity and advertised capabilities |
| `SelectControlType` | CEM → Tulip | Select an advertised control mode |
| `PowerMeasurement` | Tulip → CEM | Report available real electrical power measurements |
| FRBC description/status messages | Tulip → CEM | Describe storage, permitted fill behaviour and current status |
| FRBC instructions | CEM → Tulip | Request permitted actuator behaviour within the model |
| `ReceptionStatus` | Receiver → sender where required | Correlate acceptance/rejection with the original message |

Message identifiers shall support correlation. ReceptionStatus shall reference its
subject message and shall not create an acknowledgement loop. Invalid content,
unsupported selections and instructions inconsistent with the active model shall
receive the appropriate protocol error handling rather than trigger an actuator.
A reception acknowledgement shall not be treated as proof of physical execution.

## 7. Heat-pump and buffer control model

FRBC shall represent the installation as thermal storage with heat-production
options. The CEM shall schedule behaviour using the capabilities published by
Tulip; it shall not send arbitrary writes to compressor, valve or Modbus registers.

The Tulip model shall define the usable buffer range, current estimated storage
state, permitted production options, operational constraints and applicable
uncertainty. Buffer size, sensor placement, usable temperatures and conversion
between measured conditions and the storage representation shall be calibrated
for the installation. Exact numerical parameters and FRBC schema fields shall be
specified in the model integration before control is released.

Tulip shall translate valid FRBC instructions into requests to its existing local
control layer. That layer shall determine the admissible heat-pump operation and
master/slave coordination. Electrical power limits and thermal fill rates shall
not be treated as interchangeable quantities without the required model mapping.

Example intended operation:

1. Tulip reports available thermal-storage capacity and valid production options.
2. The CEM requests an available option to increase stored heat during a preferred
   energy period.
3. Tulip checks the instruction, current operating conditions and local limits.
4. The local controller executes the admissible behaviour and Tulip reports status.
5. As storage fills or availability changes, Tulip updates the model/status so the
   CEM can revise its request.

This example describes the intended interaction; it is not a prediction of energy
savings or a claim that any specific buffer model has already been validated.

## 8. Measurements and status

Real measurement publication shall identify the measured quantity, unit, timestamp
and coverage. An installation-level value shall represent the declared equipment
boundary, including the relevant cascade units and auxiliaries where specified.
A master-only reading shall not be labelled as whole-installation consumption.

Values shall be derived from available equipment measurements or explicitly
identified estimates. Missing, stale or invalid inputs shall not be replaced by
synthetic zero readings presented as real data. Model/status changes affecting
flexibility shall be communicated so the CEM does not continue using obsolete
capabilities. Measurement intervals, change thresholds and freshness limits shall
be fixed in the released resource profile; no universal sampling rate is assumed.

## 9. Local authority, safeguards and fallback

Equipment protection shall retain priority over energy optimisation. The local
adapter shall consider operating mode, faults, temperature limits, compressor
minimum timings, defrosting, antifreeze and the installation's comfort constraints.
S2 shall not bypass the existing protective control path.

External-control permission shall be revocable by the authorised user or installer.
When unavailable, the interface shall communicate the applicable non-controllable
or unavailable condition. Instructions shall be checked for their validity period
and active model/session. Expired or stale instructions shall not remain as
indefinite overrides or be blindly replayed after reconnect.

On communication loss or instruction expiry, Tulip shall return to a defined local
control policy consistent with safe autonomous heating. Exact transition timing
and cancellation behaviour shall be part of the control integration acceptance
criteria. A fault indication shall not be misrepresented as successful execution.

## 10. Liveness, recovery and coexistence with logging

Tulip shall supervise WSS using Ping/Pong. The baseline local policy is a Ping
30 seconds after opening or after the previous matching Pong, with a 15-second
matching-Pong deadline after the full Ping is accepted by TLS. Only a Pong with
the corresponding payload shall complete that probe. Incoming CEM Pings shall be
answered. These values are Tulip policy defaults, not universal S2 deadlines.

On connection failure, the S2 owner shall release its resources and obtain a fresh
session. Retry delays shall be bounded to avoid rapid connection storms.
Configuration, trust, pairing or storage failures shall be exposed for corrective
action. The baseline coordinator blocks after five consecutive failed attempts;
a successfully observed open channel resets that budget. It does not promise
indefinite retries for every failure category.

S2 and operational logging shall own separate connections. A shared network
manager shall coordinate stack startup, link/address status and teardown
notifications. Both services still share the controller's network hardware and
memory budget; shared-resource behaviour shall be included in system validation.

## 11. Interoperability and installation acceptance

A suitable CEM shall provide the configured communication-server role, compatible
S2 connection/message versions, agreed trust/pairing behaviour and support for the
selected Tulip resource profile. FRBC capability cannot be assumed merely because
a product advertises generic S2 support. No named commercial CEM compatibility is
asserted by this specification.

Installation acceptance shall demonstrate authenticated session setup, bidirectional
messages, correct resource identity, valid measurements, permitted control and
rejection of invalid requests. It shall also demonstrate local-protection priority,
instruction expiry, communication-loss fallback, restart/credential recovery and
stable coexistence with logging. Evidence shall identify the firmware build,
configuration, equipment model and CEM used. This document specifies the intended
interface and acceptance scope; it does not replace that build-specific evidence.

## 12. References and configuration decisions

Protocol references:

- [S2 specification overview](https://docs.s2standard.org/docs/specs/).
- [S2 Connect 1.0.0](https://docs.s2standard.org/s2-connect/1.0.0/discovery-pairing-authentication/).
- [Official S2 JSON message schemas](https://github.com/flexiblepower/s2-json).

The version baseline, Tulip client role and endpoint operations above follow the
selected Tulip architecture. Final CEM selection, commissioning/pairing integration,
FRBC numerical model, measurement coverage, update intervals and detailed fallback
transitions shall be recorded as controlled interface decisions before release.
A later change shall update this specification and the associated interoperability
tests; it shall not be inferred from an undocumented installation assumption.
