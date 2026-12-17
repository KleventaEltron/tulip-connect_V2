# WebSocket heartbeat

The S2 transport probes the CEM 30 seconds after opening, then 30 seconds after
receiving each matching Pong. It uses a fresh eight-byte random payload and
accepts only an identical Pong while a probe is outstanding. Other messages,
unsolicited Pongs and mismatched Pongs do not extend the deadline. Incoming CEM
Pings still receive an automatic Pong, including during fragmented text messages.

The 15-second reply deadline starts after the complete masked Ping has been
accepted by TLS. This confirms WebSocket responsiveness, not application-level
processing of S2 messages. ReceptionStatus handling remains separate.

Only one probe is outstanding. A queued probe has a ten-second send deadline;
existing write-stall protection also applies. A timeout releases only the S2
connection. The existing coordinator obtains a fresh authenticated session and
reconnects. No logging, shared stack, physical pump control or EEPROM layout changes.
Timers support unsigned millisecond wrap. Main-loop polling determines exact timing.

S2_TRANSPORT_SetHeartbeat configures interval/reply deadlines while stopped.
Both zero disables probing; other values must both be nonzero and <= INT32_MAX.
Defaults apply automatically. Counters pingsSent/pongsMatched reset at Start;
heartbeatTimedOut survives cleanup until the next Start and is copied to APP status.
These diagnostics and probe bookkeeping use a small fixed amount of RAM, no heap.

## Hardware test

1. Clean and Build in MPLAB because shared structure sizes changed. No firmware
   files were added; existing project entries suffice. Program as usual.
2. If programming erased EEPROM, stop the PC server and run
   `python tools/s2_comm_test/server.py reset-device` before starting it again.
   Do not reset PC tokens for a normal restart with preserved EEPROM.
3. Run `python tools/s2_comm_test/server.py serve --bind 192.168.0.106`.
   After the usual communication PASS, leave it connected for several minutes.
   UART should repeatedly show `S2 HEARTBEAT: Ping sent` and
   `S2 HEARTBEAT: matching Pong received`. PC prints Ping/Pong confirmation.
4. Stop the server and restart with
   `python tools/s2_comm_test/server.py serve --bind 192.168.0.106 --ignore-pings`.
   Allow reconnection and the normal message exchange. The PC deliberately
   suppresses Pong. About 45 seconds after WebSocket opens, UART should show
   `S2 HEARTBEAT: timeout; reconnecting`, followed by a new session/exchange.
   This mode keeps the connection open specifically to exercise heartbeat failure.
5. Restart without `--ignore-pings`, preserving PC token state and board EEPROM.
   Confirm repeated matched Pongs resume and logging continues normally.

Host tests cover partial Ping writes, correlation, missing/wrong Pongs, blocked
writes, timer wrap, configuration, cleanup and actual fixture Pong/silence behavior.
Hardware soak and concurrent logging validation remain necessary on the board.

## Persistent reconnect while enabled (26 November 2026)

Temporary DNS, TCP, TLS-handshake/transport and session/channel failures keep
retrying for as long as S2 is enabled. Delays are 5, 10, 20, 40, then 60 seconds,
remaining capped at 60 seconds; the failure counter saturates safely. There is
no five-attempt cutoff. Message exchange/queue failures also restart the owner
after 60 seconds with fresh message state. Existing pairing and rotated tokens
are retained; no pairing code is reused. OFF closes the session and cancels
owner retries. Invalid credentials/unpaired state, certificate trust failures,
invalid configuration and storage errors remain blocked rather than bypassed.
Test: 40 consecutive DNS failures, automatic recovery when the CEM becomes
reachable, and no further attempts after Stop; owner retry wait and OFF cancellation.
