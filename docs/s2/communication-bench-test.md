# S2 communication bench test (no pump control)

This milestone provides an opt-in device test and local PC CEM. It tests S2 Connect
HTTPS authentication/token rotation, WebSocket upgrade, S2 JSON exchange and
correlated responses. Nothing here activates FRBC or calls pump/control setters.
Default firmware remains OFF and performs no bench token writes or connections.

## What is exchanged

Both peers send Handshake, using the current v1.0.0 JSON profile also selected by
the HTTPS session. The CEM sends HandshakeResponse. The diagnostic RM then sends
ResourceManagerDetails for the real Tulip controller/installation identity,
advertising only NOT_CONTROLABLE. The identity uses the controller EUI-64 and
existing firmware-version constant; it does not represent real power telemetry. It provides one synthetic 0 W ELECTRIC.POWER.L1 sample with
UTC timestamp; this is not read from the heat pump. The test server acknowledges
these messages, selects NOT_CONTROLABLE, then deliberately attempts to select
FILL_RATE_BASED_CONTROL. The device responds INVALID_CONTENT to that unsupported
selection. It never advertises FRBC or receives/executes an FRBC instruction.

ReceptionStatus correlates subject_message_id with the original message. It is
never acknowledged again. The firmware and server independently print PASS after
the expected positive/negative exchanges. Arbitrary text echo is not the pass
criterion. This diagnostic subset is not a full S2 RM or interoperability certification.

## Files and ownership

- src/files/s2/s2_test_messages.c/.h: bounded parser, handshake/response queue,
  diagnostics, hardware-derived resource identity, simulated measurement and
  rejection of control messages.
  Reception callback only queues replies; transport APIs are called outside it.
- src/app_s2_comm_test.c/.h: opt-in bench owner, first provisioning of an EMPTY
  journal, real SAME54 backend, session coordinator and message dispatch.
- src/files/s2/s2_comm_test_config.h: TULIP_S2_COMM_TEST_ENABLE defaults to 0.
- tools/s2_comm_test/server.py: local TLS/HTTPS/WebSocket CEM and fixture generator.
- tests/s2_messages: C tests, pinned official schemas and loopback integration test.

main calls the empty/default bench hooks after normal S2 initialization/tasks.
The existing session coordinator now accepts optional ipv4Override as an explicitly
provisioned route. TLS still verifies the configured hostname and CA; only DNS
lookup is bypassed. This makes the first LAN test possible without changing DNS,
mDNS, hosts files or logging settings. Zero preserves the existing DNS behavior.
No shared stack or logging configuration changes are made.

The message engine receives controller identity only and remains isolated from
actual heat-pump measurements and control state. There are no
pump/valve/relay/Modbus controller dependencies in the message engine or bench owner.
This means S2 messages cannot change the pump through this test. The normal
firmware still runs its existing autonomous pump control.

## First hardware run

Use a bench unit for the first run. This uses the already reserved EEPROM token
ranges; it does not reserve more EEPROM. Physical power-cut/sector-reallocation
qualification and whole-main-loop storage timing remain pending. Avoid interrupting
power during initial credential provisioning in this first communication test.
Do not treat this as a field release.

From the inner `tulip-connect_V2` project directory, on the PC:

1. Install Python dependencies (Python 3.10+):

   `python -m pip install -r tools/s2_comm_test/requirements.txt`

2. Generate a private bench identity and certificate for the PC's reachable IPv4:

   `python tools/s2_comm_test/server.py init --ip 192.168.1.50`

   Replace that address with the actual PC address. This creates private files in
   tools/s2_comm_test/local and src/files/s2/s2_comm_test_local.h. Both are ignored
   by Git. No secret tokens are printed. Generated certificates last 30 days.
   The generated identity is NOT automatically trusted by any production CEM.
   Init refuses to overwrite an existing identity/header; retain them for reruns.

3. Start the server on that PC address:

   `python tools/s2_comm_test/server.py serve --bind 192.168.1.50`

   The default bind without --bind is loopback only and cannot accept the board.
   The board must be able to reach TCP port 8443 on the PC; allow that connection
   in the PC firewall if necessary. This tool does not change firewall rules.

4. In src/files/s2/s2_comm_test_config.h set TULIP_S2_COMM_TEST_ENABLE to 1.
   Reopen the MPLAB project if its file view is stale, then Clean and Build using
   the correct application/bootloader configuration and program the bench unit.
   This change deliberately activates the test; no such change is enabled in the
   supplied code. Do not separately activate manual APP_S2 session injection.

5. Keep the normal Ethernet network and valid SNTP clock available. Certificate
   time validation is enforced. The test waits for network and time, checks actual
   EEPROM configuration (currently SBLK=1/PSZ=3), and loads the journal. Only a
   completely EMPTY journal is provisioned with the generated initial token.
   Different pairing, invalid records and storage failures stop without erasing
   settings or replacing unknown credentials. A paired/occupied store needs an
   explicit migration/reset decision; there is no automatic erase button here.

6. Observe the UART console and PC console. Expected firmware progress:

   `S2 COMM TEST: starting simulated NOT_CONTROLABLE resource`

   `S2 COMM TEST PASS: handshake, resource details, simulated measurement and rejected control acknowledged; TX=... RX=...`

   The PC independently prints `S2 COMM TEST PASS: both directions, ...`.
   Seeing only a socket connection or only TX is not sufficient.

The device's existing coordinator status exposes detailed failure categories.
A blocked connection also prints its error/TLS/HTTP status (no credentials).
The message test has a 30-second deadline while WebSocket is open. The PC server
answers WebSocket Pings. The controller sends a probe every 30 seconds after
opening or receiving a matching Pong; a missing reply triggers reconnect after
15 seconds. The fixture has a 90-second read timeout, normally refreshed by Pings.
See [heartbeat.md](heartbeat.md) for normal and silent-peer hardware tests.

Keep config.json, state.json, certificates, the private key and generated header
from the same identity together. The server persists rotated tokens across normal
restarts, and the device resumes them from EEPROM. Recreating only one side's
identity causes authentication/binding failures by design. Never delete a real
unit's token store merely to make this test pass. A torn first provisioning save
requires explicit recovery; unknown EEPROM records are not overwritten.

After testing, set TULIP_S2_COMM_TEST_ENABLE back to 0 and rebuild. Persisted lab
credentials remain in the reserved token slots; disabling does not erase them.
Generated private material is ignored by Git and should remain local.

## After programmer-induced EEPROM erasure

The programmer used on this bench erases EEPROM after programming. The board
then uses the original provisioning token again, while the dummy CEM normally
retains a rotated token. HTTP 401 / coordinator error 9 is expected for that
mismatch; changing TCP buffers does not repair it.

Stop the server with Ctrl+C and wait for the shell prompt. After an EEPROM-erasing
program operation, run:

`python tools/s2_comm_test/server.py reset-device`

`python tools/s2_comm_test/server.py serve --bind 192.168.0.106`

Then reset/power-cycle the controller so its blocked bench task starts again.
No firmware rebuild is required merely to run this PC command. Do not rerun init:
reset-device preserves config.json, certificate, key, node IDs and generated header,
backs up an existing state.json and restores the original lab token. Old rotated
credentials are no longer accepted after the reset. Updated server processes hold
a lease to exclude reset-device while running; always stop the server first,
including an older process started before the lease support was added.

For subsequent reprogramming, stop the PC server before programming, reset its
bench state, restart it and reset the board. This avoids accidental token rotation
between server reset and EEPROM erasure. Do not reset server state after an
ordinary controller restart that preserved EEPROM, since that would introduce a
mismatch. Production updates must preserve pairing credentials or perform explicit
re-pairing; this offline bench reset is not a production recovery protocol.

## Memory

No bench workspace is allocated in the OFF build. The enabled bench uses the
compact limits in src/files/s2/s2_limits.h: 640-byte WebSocket messages,
512-byte HTTP/upgrade headers, 128-byte TLS I/O chunks, 1024-byte HTTPS JSON,
768-byte HTTP requests, 1024-byte trusted CA and three 640-byte reply slots.
These limits cover the generated fixture; they are not future FRBC payload limits.
The normal/OFF profile retains the original larger protocol limits.

HTTPS and WebSocket use a single retained CA copy in the channel workspace.
The enabled SAME54 work context is 15,272 bytes and the diagnostic messages
context is 2,264 bytes, plus small backend/bookkeeping fields: roughly 18 KB total.
This replaces the original roughly 60 KB bench allocation, which did not fit
alongside the project's configured 160,000-byte heap. No heap reduction or EEPROM
allocation change was made. Clean and Build is required whenever the profile is
changed because context layouts differ between the ON/OFF builds.

A full link using the existing project objects and recompiled compact S2 sources
passed with a 160,000-byte heap and an explicit 8192-byte minimum stack check.
The verification memory summary reported 91,790 bytes static data and 170,354
bytes outside that static allocation (the latter must cover heap and stack; it
is not additional free space after the heap). The ROM origin stayed at the
programmer build's existing 0x0. No image was flashed and no project heap, linker
script or bootloader settings were altered. Hardware peak heap/stack use still
needs observation during simultaneous logging and S2 TLS.

## Verification performed

The C test executable links only the diagnostic handler and cJSON. It checks state
ordering, invalid messages/duplicate fields/decoded NUL, response loops, queue
bounds, entropy failure and rejection of control selection. An interactive mode
then drives that same C code against the actual local PC server over verified
TLS, HTTPS token rotation and masked WebSocket frames. The outbound C messages
and server replies are validated against pinned official JSON schemas. Both peers
confirmed PASS. No pump module is linked into this executable.

Run with the installed compiler:

`python tests/s2_messages/run_tests.py --cc <C-compiler>`

The server portion requires the Python dependencies above. Certificate generation
and tokens in this automated test stay in a temporary directory, the listener binds
127.0.0.1 only, and is shut down afterward. Nothing is flashed to hardware.
Both disabled and enabled device branches compile with strict XC32 SAME54 checks;
the enabled compile uses a temporary artifact fixture, leaving the project flag OFF.
Existing coordinator/application/HTTPS/session/TLS regressions remain relevant.
Actual board TLS interoperability, logging concurrency and EEPROM power-cut behavior
must still be confirmed on hardware.

Official references checked 2026-11-12:
- https://github.com/flexiblepower/s2-json (pinned commit and schema hashes in tests/s2_messages/spec/UPSTREAM.json)
- https://docs.s2standard.org/model-reference/Common/Handshake/
- https://docs.s2standard.org/model-reference/Common/ReceptionStatus/
- https://docs.s2standard.org/model-reference/Common/ControlType/

NOT_CONTROLABLE is the standard spelling. v1.0.0 is the only offered/accepted
message-version string in this test; no beta/older version fallback is enabled.

## Regression profiles

General WebSocket/TLS/HTTP regression runners explicitly compile the normal
profile, independently of the bench flag selected in the developer's firmware.
The diagnostic C/PC integration runner explicitly uses the compact profile.
The coordinator can exercise both profiles:

`python tests/app_s2_session/run_tests.py --cc <compiler>`

`python tests/app_s2_session/run_tests.py --cc <compiler> --bench`

Only s2_limits.h is a new MPLAB header for the memory fix; no extra C source
needs to be added. The compact certificate limit is checked against the fixture.


## Real resource identity milestone (23 November)

The opt-in hardware owner now starts the diagnostic engine with eui64 and
THIS_FIRMWARE_VERSION (the same version encoding used by logging). It waits for
verified EUI availability. All-zero/all-FF identifiers are rejected; there is no
fallback to a shared simulated identity on hardware.

ResourceManagerDetails contains:
- resource_id: tulip-connect- followed by the 16 lowercase hexadecimal EUI digits.
- name: Tulip heat pump and buffer.
- manufacturer: Tulip; model: Tulip Connect V2 (identity of the RM/controller).
- serial_number: the controller's existing EUI-64 in uppercase colon-separated form.
- firmware_version: major.minor.patch decoded from THIS_FIRMWARE_VERSION.
- One electricity-consumer role; NOT_CONTROLABLE as the only selectable control.

This resource ID represents the installation managed by this controller, including
a master-following cascade, not individual slave units. It is independent of the
already paired S2 Connect node UUID and remains stable across reconnects, token
rotation and firmware updates. Replacing the controller/EUI changes the resource
identity. No pairing IDs, tokens, EEPROM reservations or logging settings changed.
The name is currently a fixed default, not a new user-configurable setting.

PowerMeasurement is STILL the synthetic 0 W bench sample. No real measurements,
FRBC model or physical control were added. The legacy simulated Start API remains
for diagnostic unit tests; hardware uses S2_TEST_StartDevice exclusively. The PC
CEM recognises both cases, validates real metadata and prints S2 Tulip identity
followed by an explicit simulated-measurement warning.

Hardware verification:
1. Stop the old PC server. Clean and Build, then program the new firmware. Existing
   source entries suffice; no firmware files were added this iteration.
2. If programming erased EEPROM, use the existing offline reset-device procedure;
   otherwise retain the rotated token state. Do not regenerate the lab identity.
3. Restart server.py serve with the PC's current bind address and restart the board.
4. Check PC output for S2 Tulip identity. Compare the serial with logging's controller
   EUI and the firmware with THIS_FIRMWARE_VERSION; no version bump is made here.
5. Confirm both sides report PASS, simulated measurement is acknowledged, FRBC is
   rejected and heartbeat continues. Reconnect and confirm resource_id stays equal.

Host tests validate the official message schemas and real identity over actual
TLS/HTTPS/WebSocket fixture exchange, stability across restart/version changes,
different-EUI uniqueness, invalid EUI rejection, compact buffer fit and existing
control rejection/heartbeat behaviour. S2 app/session/transport regressions and
XC32 full firmware link passed. Real-board identity validation remains pending.


## Existing meter input: 24 November 2026

The hardware bench now publishes optional measured power rather than a synthetic
zero. Communication PASS covers the handshake, Tulip identity, correlated replies
and rejection of unsupported control; it does not assert meter availability.
The host integration test uses a clearly synthetic 1234.5 W fixture and separately
exercises communication without any PowerMeasurement.

Source: the existing validated master Modbus power-consumption read, with no new
requests and no changes to DLT645 reception, decoding, storage or forwarding.
A passive completion observer copies the input snapshot after cache writes.
The SolarEast V1.4.3 register table defines outdoor electrical input power as
0x03BE (high word), 0x03BF (low word), unsigned 0.1 W. For example, high=0,
low=12345 gives 1234.5 W. This is master outdoor-unit power only: it excludes
unmeasured indoor/auxiliary loads and is not an aggregate of cascade slaves.
The resource name and bench console explicitly identify this meter scope.

### Phase configuration and validity

In `src/files/s2/s2_comm_test_config.h`, `TULIP_S2_METER_PHASES` defaults to **0**
(unknown). Set **1** only for an installation verified to be single-phase; **3**
identifies a three-phase installation. No EEPROM space is added. This bench
configuration will need an installation-facing setting in a later step.

Unknown or three-phase configurations do not send power. The available total
cannot be split into phase active powers, and balanced loading is never assumed.
Single-phase data additionally requires nonzero phase-A voltage, zero phase-B/C
voltage fields, no rejected sentinel fields, and a valid UTC observation time.
All-zero registers are unavailable, not proof of a missing meter chip. A genuine
zero-power value with valid voltage is reportable. Phase-A is represented by S2
ELECTRIC.POWER.L1 according to the single-phase convention.

Freshness starts on each completed register response, including unchanged data.
Measurements expire after 120 seconds and are published at most once every
30 seconds, only after a new response and acknowledgement of the prior sample.
The timestamp records observation time. Reconnection may republish a still-fresh
sample. Missing, invalid or stale readings produce no fabricated value and do
not interrupt the S2 connection. UART meter state meanings: 0 unavailable,
1 valid, 2 stale, 3 unsupported/unknown phase configuration, 4 invalid, 5 no UTC.
A missing acknowledgement currently pauses subsequent measurements; reconnection
clears this condition. A message-level acknowledgement deadline remains future work.

### Hardware checks

1. Keep the existing CEM setup; restart its updated server script. Existing pairing
   and certificates remain valid. Compile the firmware and confirm communication
   PASS with the default unknown phase setting: no power is expected.
2. On a verified single-phase pump with working meter data, configure phases=1,
   rebuild and check the CEM's printed watts and observation timestamp against
   the pump's existing meter readings. The result is master outdoor power only.
3. On a pump without usable meter registers, expect no PowerMeasurement while
   heartbeat, reconnection and logging continue normally.
4. For three-phase installations use phases=3; expect meter state 3 and no power
   message. No balanced-load claim or inferred phase split is made.
5. Stop fresh register responses and verify that measurements cease after at
   most 120 seconds; restore responses and check publication resumes.
6. Repeat cable reconnection and overnight logging tests on hardware. Host tests
   and target linking do not establish real meter compatibility or long-term uptime.

New firmware files: `src/files/s2/s2_power.c` and `s2_power.h`. Both are registered
in the local MPLAB project. Reload the project if the logical tree is stale;
if using another project copy, add the source/header there as existing files.


## Double-click PC launcher

From the project root, double-click **Start S2 Server.cmd**. It runs the existing
Python installation, detects active local IPv4 adapters, and starts the existing
private dummy CEM. There is no need to open PowerShell or type the serve command.
With multiple addresses, select the adapter on the controller LAN, not a VPN or
virtual adapter. A single usable address is selected automatically. The adapter
listing does not establish that the controller can reach that network.

The launcher updates only `S2_COMM_TEST_IPV4` in the private generated firmware
header when necessary. It preserves pairing, certificates, tokens, the TLS
hostname and all other header contents. It never initializes or resets the bench
identity. Stop any existing server before launching another instance. The console
remains visible and Ctrl+C stops the server. This is a Windows command launcher,
not a standalone executable; Python and the existing server dependencies remain
required. Missing dependencies are reported with the installation command.

**An IP change still requires Clean and Build plus programming the controller.**
The current IPv4 override is compiled into firmware; starting a server cannot
change the address in an already programmed controller. No rebuild is needed
solely to restart the server when its address is unchanged and the installed
firmware already uses that address. To prevent repeated IP changes, a DHCP
reservation for the PC on the router is the simplest bench arrangement. Runtime
endpoint configuration or discovery would be a separate firmware step.

For a repeatable scripted choice, run
`python tools/s2_comm_test/launch.py --ip <active-PC-address>`.
The selected IP is checked against the active local adapter list. Existing
firewall rules must permit the Python server on the configured port; the launcher
does not modify firewall or router settings.


Launcher dependency troubleshooting: the Windows launcher tries `python` first,
then `py -3`, preferring an interpreter that can import both `jsonschema` and
`cryptography`. It prints the selected interpreter path. If a dependency is still
missing, it names the module and prints a PowerShell installation command using
that exact interpreter and an absolute requirements path. Execute that command,
then reopen the launcher. The initial CMD warning about a UNC working directory
is harmless here: the launcher uses `pushd` to enter the network project folder.


## Read-only FRBC thermal shadow — 24 November 2026

This step adds an internal, read-only thermal-storage model. It is a foundation
for FRBC, **not an implementation of the executable FRBC wire profile**.
ResourceManagerDetails still advertises NOT_CONTROLABLE, FRBC selection remains
rejected, and no FRBC system descriptions, forecasts or instructions are sent or
accepted. The PC CEM does not yet receive this model. Existing S2 communication,
optional power reporting and logging continue unchanged.

### Data flow and files

- `app_in_outputs.c` retains the existing ADC/DMA and NTC conversion sequence.
  Immediately after `AdcVerwerk()` it notifies the S2 bench owner of the existing
  heating-buffer temperature, in 0.1 degree Celsius. It does not change sensor
  calibration, conversion, filtering, alarms, setpoints or outputs.
- `app_s2_comm_test.c/.h` owns the shadow state while the bench is enabled. Its
  notification only copies a completed sensor result and its monotonic observation
  time. A fresh identical reading counts as a new observation. No serial or
  network I/O occurs in that notification. When the bench is disabled it is a no-op.
- New `files/s2/s2_frbc.c/.h` contains a portable calculation module with no pump,
  network, EEPROM or output dependencies. Snapshot reads do not mutate its state.
  It uses fixed-size structures and integer arithmetic without heap allocation.
- The bench task prints a diagnostic summary at most every 30 seconds. Diagnostic
  state is independent of whether the CEM is connected. Both new firmware files
  are registered in the local MPLAB project; reload the project view if necessary.
- Host tests are under `tests/s2_frbc`; they are not linked into firmware.

### Commissioning parameters

Configure these macros in `files/s2/s2_comm_test_config.h`:

| Parameter | Meaning | Default |
| --- | --- | --- |
| TULIP_S2_BUFFER_VOLUME_LITRES | Effective usable heating-water volume, litres | 0: unconfigured |
| Lower/upper buffer bounds | Derived from active heating control; no separate portal setting | Unavailable until valid heating inputs |

These model limits do not alter pump operating limits or temperature settings.
The model currently accepts 1–100000 litres, minimum at least 0 degrees Celsius,
maximum at most 95 degrees Celsius, and maximum greater than minimum. These are
calculation bounds, not a declaration of safe operating limits for an installation.
Volume zero leaves storage unavailable. Temperature bounds now follow active heating control as described below. No production commissioning UI or EEPROM
allocation is added in this step. Use the effective volume represented by this
sensor/model; do not multiply the buffer volume by the number of cascade pumps.
DHW storage, simultaneous circuits and per-slave thermal models are not included.

### Calculation and validity

The initial approximation treats the water as uniformly mixed, with density
1 kg/L and specific heat 4186 J/(kg K). Capacity is approximately
`volume_litres * 4186 * (Tmax_C - Tmin_C) / 3600` Wh. Stored energy uses the current
temperature in place of Tmax, bounded to the configured interval. Fill level is
`(T - Tmin)/(Tmax - Tmin)` bounded to 0–100%, represented internally as 0–1000.
Energy is rounded to whole Wh. Remaining headroom is rounded capacity minus
rounded stored energy, keeping the displayed energy balance consistent.

Example only: 200 litres, 30–50 degrees Celsius, measured 40 degrees Celsius:
capacity 4651 Wh, stored 2326 Wh, headroom 2325 Wh, fill 500/1000 (50%). These
numbers are test fixtures, not default installation settings.

The existing sensor alarm sentinel and temperatures outside the conversion range
are invalid. A sample expires exactly 30 seconds after its actual conversion;
periodically reading the same cache does not refresh it. Repeated completed
conversions with the same temperature do refresh it. No UTC clock is required
for this local calculation. Freshness is independent of CEM connectivity.
Temperatures below or above the configured useful range produce explicit flags
and bounded fill; they do not create an alarm or change pump behaviour.

UART state codes:

| State | Meaning |
| --- | --- |
| 0 | Buffer parameters not configured |
| 1 | Invalid buffer configuration |
| 2 | No completed sample yet |
| 3 | Invalid sensor sample |
| 4 | Stale sample |
| 5 | Calculation ready |
| 6 | Active heating-buffer band unavailable |

`temp_valid=1` means the temperature is usable, even if the storage parameters
are not configured. `storage_valid=1` is required before interpreting capacity,
energy or fill. Zero fields with storage_valid=0 are unavailable placeholders.
The temperature is a single-sensor estimate: stratification, glycol, sensor bias,
pipe losses and heat losses are not modelled. No thermal fill rates, COP,
available heating output, loss forecasts or actuator operating modes are invented
from the electrical power reading.

### Validation and next boundary

Host tests cover energy units and rounding, range endpoints, above/below-range
readings, missing/invalid configuration, missing/invalid/stale samples, timer wrap
and immutable snapshots. XC32 compiles and links the changed SAME54 modules,
including the disabled-bench path. Hardware checks remain necessary: compare
UART temperature to the existing buffer reading, configure a known buffer,
verify expected fill and exercise sensor failure/staleness.

The next FRBC work must establish actual actuator capabilities and thermal fill
rates, loss behaviour, constraints and availability, and then serialize the model
using the chosen FRBC schemas and sequencing. This shadow model alone does not
justify advertising FILL_RATE_BASED_CONTROL or claiming FRBC interoperability.


## Dynamic heating-buffer band update — 24 November 2026

Separate minimum and maximum temperature macros have been removed from the
hardware bench. Its model now derives the band from the existing heating cycle
instead of requiring additional portal fields. Effective buffer volume is still
required for storage calculations; its current bench default remains zero.
Portal-to-EEPROM commissioning has not been implemented by this change.

`HEATING_MODE_GetBufferBand()` is a read-only accessor in `files/heating_mode.c/.h`.
It uses the same sources as `setTemperatureOperatingCycleHeating()`:

- Without a heating curve: `getHeatingSetpoint()`, already in 0.1 degrees Celsius.
- With a heating curve: `getHeatpumpHeatingSetpoint()` multiplied by 10.
- Restart differential: the existing cached pump register 0x011A multiplied by 10.
  Tulip already synchronizes that register from its existing heating differential
  EEPROM setting. The model follows the cached value used by buffer control;
  it does not substitute a desired but not yet synchronized EEPROM value.
- Lower bound: heating setpoint minus restart differential.
- Upper bound: heating setpoint plus 1 degree Celsius, matching the existing
  `>= setpoint + 10` buffer stop condition. This is a detail of the actual code,
  not a change introduced for S2. The setpoint itself is not labelled as this
  buffer controller's stop threshold.

Thus a 50-degree setpoint and 5-degree differential give 45–51 degrees Celsius;
48 degrees is 50% fill in that band. Fifty degrees is approximately 83.3%, not
100%, under this mapping. Zero fill represents the normal restart threshold,
not the absence of all useful thermal energy. Other pump-internal restrictions
can still affect actual compressor operation; these are buffer-controller
thresholds, not a guarantee of exact observed compressor switching temperatures.

The accessor is available only in normal HEATING mode with buffer-sensor control
active. It returns unavailable during initialization, other modes (including
combined DHW/heating), DIP-selected regulation without the buffer sensor, or for
missing/invalid setpoint or differential values. No default 5-degree differential
is invented. A zero differential is treated as unavailable for this initial
model. Valid model bounds must remain within 0–95 degrees Celsius.

The S2 bench task refreshes this band each task cycle, so setpoint and differential
changes update the model without reinitializing or refreshing its temperature
sample. Sensor freshness remains tied to the real ADC conversion. UART adds
`band_valid`, `min_deciC` and `max_deciC`; `band_valid=1` can appear while
`storage_valid=0` if volume is not configured. Missing volume remains state 0;
with configured volume, an unavailable runtime band is state 6.

No heating-cycle conditions, setpoints, EEPROM contents, pump commands, DLT645
handling or CEM messages were changed. FRBC remains a local shadow; the CEM sees
NOT_CONTROLABLE. No new firmware files are required for this update.


## Portal configuration ready on Connect — 24 November 2026

Connect now accepts complete installation settings through the existing portal
settings response and stores them in a 48-byte journal. Volume, estimated thermal
output, phase configuration and validity flags can update the model at runtime;
minimum/maximum buffer temperatures still derive from existing heating control.
The portal itself is not implemented here. See `portal-installation-settings.md`
for exact addresses, units, JSON payload, appended applied report and persistence
limitations. This supersedes the earlier statement that EEPROM commissioning was
pending. FRBC wire support and physical control remain pending.


## Persistent S2 switch update 25 November 2026

Communication now defaults OFF, including upgrades with legacy installation
records. TULIP_S2_COMM_TEST_ENABLE controls code availability only. Deliver C035=1
through settings to start; C035=0 stops local sessions and retains commissioning
and pairing. FRBC SHADOW diagnostics can continue while communication is off.
The authoritative contract is portal-installation-settings.md, profile
s2-v2-legacy472: explicit report schema 2, eleven appended words, always present.
Earlier eight-word reporting statements describe v1 only. Physical control
remains disabled. Portal capability gating and hardware acceptance are required.


## Configurable CEM endpoint 25 November 2026

The communication owner now uses the persisted s2_connection object, not
s2_comm_test_local.h. Merely starting the PC server/changing that old header
cannot provision a controller. The current portal contract is version 3,
s2-v3-legacy472, with 37 appended report words (509 total). C030-C035 rules stay
unchanged. Supply the already-paired node UUIDs/bootstrap token and a provisioned
CA of at most 448 DER bytes. The older RSA bench CA may exceed this cap; there is
no insecure fallback. The portal's independent 322-byte public test fixture
matches the firmware parser/digest. See portal-installation-settings.md for exact
limits, readiness, migration and untested real-hardware acceptance items.
