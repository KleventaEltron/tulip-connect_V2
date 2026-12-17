# Repeated HTTP 422 with TL/WL rows but no settings retrieval

State 11 is the response to `POST /api/v1/combined_log`, before the settings GET.
A rejection retries the failed upload (backoff capped at 60 seconds). The previous server
controller wrote each known device's log before processing the next device;
an unknown later cascade device returns 422 without rolling back earlier rows.
That explains how TL and master WL rows can appear each minute even though the
combined transaction failed and no settings download follows.

The matching portal fix now accepts registered devices, reports unregistered
devices, and deduplicates retries. See `partial-acceptance.md` for the replacement
contract and rollout order; the old failure can persist until that server change
and its migrations are actually installed.

A confirmed firmware fault was that `0xFFFF`, the unknown cascade-status value,
was interpreted as all slave bits being set. It now means no confirmed slaves
for this upload: send Connect and master only. A known valid populated mask
continues to include its slaves. This matches the existing Modbus poller's
treatment of unknown cascade status. The actual field incident still requires
the response message to distinguish this from a valid but unregistered slave or
another validation failure.

HTTP error diagnostics now identify the request. For telemetry 422 only, they
also print the upload mask, a bounded public server message, and up to four
validation field names. They do not print rejected values, full JSON bodies,
credentials or pairing responses. A remaining 422 should be investigated using
these lines; it is not evidence that DNS, TCP or TLS negotiation failed.

Regression coverage: unknown FFFF uploads only Connect/master; sparse and fully
populated known cascades remain intact; actual HTTP wire bytes decode correctly;
422 diagnostics include the endpoint/message/keys without rejected values;
S2-disabled behaviour and settings format/boundary tests still pass. The fix is
built for the current 0x60000 application origin, with S2 still disabled. No
server change, device flashing, or deployment is performed here.
