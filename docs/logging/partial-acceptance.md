# Partial telemetry acceptance and retry identity

## Wire contract

`POST /api/v1/combined_log` retains its existing timestamp/checksum/devices fields.
New firmware additionally supplies optional root `upload_id`, a UUID v4 generated
with the existing hardware random provider. It identifies a logical delivery
cycle, stays the same through unsuccessful attempts, and is replaced after a
valid accepted response. It is not a pairing credential or an EEPROM setting.
If entropy is unavailable, the controller sends the legacy format rather than
blocking telemetry. No additional device memory journal is introduced.

Each attempt still uses current sensor readings and the current timestamp.
Streaming does not hold a potentially large multi-device snapshot in RAM.
Consequently, a retry with the same ID can contain newer values/timestamps:
**the first committed record per device/upload ID wins**, and a retry must not
be rejected solely for those differences. The response must still calculate
pending settings from current server state.

For a well-formed batch, accept registered devices and skip unregistered ones:

```json
{
  "update_settings": true,
  "unregistered_devices": [
    {"type": "heatpump", "hardware_id": "SUBMITTED-BASE-W-2"}
  ]
}
```

Return HTTP 200, preserve existing accepted log-ID response fields, and include
0..17 submitted device identities in `unregistered_devices`. No customer details
are needed in that list. A true `update_settings` continues to the existing
settings GET. A false value completes the cycle at normal cadence. Firmware
prints bounded warnings but does not retry accepted rows because a sibling is
unregistered. Old firmware can ignore the added response field.
If the telemetry is accepted but the following settings exchange fails, the
retry resumes settings-only instead of resending accepted telemetry. A newly
due normal periodic upload can still start a new measurement cycle.

Malformed batches/invalid known-device data remain errors and must be validated
before log writes. Known-device writes and deduplication must be transactional,
with durable uniqueness for concurrent retries. Server failures must not be
disguised as successful uploads. Do not automatically create or assign pumps.

## Portal behaviour

The portal records/upserts an unregistered-device warning against the physical
Connect when it can be associated with an existing print. Only its assigned
installer/administrator may view it. Explicit pump registration resolves the
warning. Repeated telemetry must update that warning rather than generate a new
warning for every row. The matching portal project owns the exact database
migrations and warning UI.

Durable upload-ID deduplication applies to new firmware. Exact legacy retries
without an upload ID can also be deduplicated by the server's canonical legacy
identity. Legacy clients that reread sensors or change timestamps on retry do
not provide a stable delivery identity; their guarantee is necessarily weaker.

## Validation and rollout

Firmware regressions exercise the actual streaming request/response functions:
UUID v4 formatting; ID retained after failed attempts; new ID after acceptance;
current timestamps retained on retries; partial acceptance with settings GET;
204 completion; entropy-failure fallback; unchanged settings CSV; inactive S2;
and unknown/sparse/fully populated cascade handling. Existing transport failures
still use recovery/backoff; a successful partial acceptance does not.

Apply the matching portal code and its migrations before testing the end-to-end
behaviour against that server. Then install the updated 0x60000 image. Leave a
real W-2 temporarily unregistered on a controlled test system: Connect/W-1 should
log at normal cadence, an installer warning should identify W-2, and a pending
W-1 setting should still be retrieved. Retry an identical upload ID after
simulating a lost response: no second accepted device row should appear. After
explicit W-2 registration its logs should start and the warning should resolve.
No deployment, migration execution or flashing is performed by these changes.

Local validation completed: streaming and recovery regressions passed, including
settings-only retry after accepted telemetry. XC32 compilation/link and HEX
generation passed; the generated image starts at 0x60000 with valid application
vectors. The portal project reports 39 passing tests / 430 assertions and a
successful asset build. Concurrent deduplication was tested with isolated SQLite;
MySQL staging verification and the end-to-end hardware test remain outstanding.
The portal migration is
`2026_12_16_000001_add_log_upload_receipts_and_device_warnings.php`.
