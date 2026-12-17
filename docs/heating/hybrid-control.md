# Hybrid heating control and portal contract

## Configuration

`0xC025` (decimal `49189`), `ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES`,
is a Connect-only integer setting: **0–120 minutes**. Default: **60 minutes**.
Zero requests assistance immediately when a heating cycle starts below its
restart threshold. The existing portal hybrid-relay enable switch controls
whether the installer can edit this delay; no device capability or runtime
report is required before editing or sending it.
It uses the existing authenticated `settings_updates` address/value strings, e.g.
`{"modbus_address":"0xC025","value":"60"}`. It must never become an outdoor Modbus write.
Invalid values reject the settings batch before application. Equal retries do not
write EEPROM. EEPROM bytes **236–237** store uint16 **minutes + 1**, outside the
pairing receipt records ending at 236 and the installation journal starting at 256.
Stored 1..121 decodes to 0..120 minutes. Both legacy zero and erased FFFF read as
60, so upgrading does not accidentally select immediate assistance. No migration
or startup EEPROM write is required. Factory defaults explicitly store 61.
Existing valid configured delays remain unchanged.
Existing hybrid enable and relay
routing settings retain their addresses and meanings. Old rise/element timers are
unchanged. This feature is not implied by older S2-capable firmware versions.

## Applied settings report

All existing CSV positions, including the complete S2 report, remain unchanged.
The firmware appends **four** words after them:

`18521,1,4,60,`

These are magic `0x4859`, schema `1`, total trailer length `4` words, and the
effective persisted delay in minutes. The current 509-word layout becomes 513
words. Validate magic/schema/count and delay; do not identify support solely by
report length. A report without this trailer cannot confirm the new setting,
but it must not prevent the user editing or sending the setting.
Strip only a validated trailer before passing the prefix to the existing S2
parser. Do not shift any legacy indices or clear unrelated pending updates.

## Local diagnostics

No additional hybrid runtime fields or hybrid-present capability reports are
sent to the portal. Existing relay/temperature logging remains. State changes
print state/reason, elapsed seconds, configured delay and temperatures on UART.

States: 0 disabled, 1 idle, 2 timing, 3 assisting, 4 paused, 5 invalid inputs,
6 blocked. Reasons: 0 disabled; 1 waiting for a heating cycle; 2 waiting for
target; 3 delay elapsed; 4 target reached; 5 hot-water/valve diversion;
6 system OFF or external block; 7 invalid/stale input; 8 non-heating mode.
The software request is not feedback from the external boiler.

## Behaviour

The heating buffer starts a cycle at or below target minus the heating return
differential. Its timer does not reset on partial rises, compressor cycling,
defrost, or circulation state changes. Once the delay expires, assistance stays
requested until the buffer reaches the heating target. The outdoor unit's
existing +1 C stop margin is unchanged. The configured heating target is used;
when a heating curve is enabled, use the actual outdoor heating-temperature
register, not its operating-mode register or the display copy.

Heating-only and the heating side of combined heating/hot-water are supported.
DHW, sterilization and valve diversion pause elapsed heating time and release
assistance. Returning to heating resumes the unfinished cycle. User OFF and
applicable EVU/thermostat blocks reset it. Disabling hybrid or leaving heating
resets it. Invalid/stale buffer readings release assistance and pause the cycle;
valid readings allow it to resume. Controller restart starts a new timer;
runtime timekeeping is deliberately not written to EEPROM.
Consequently, a delay must fit within uninterrupted controller operation.
The existing daily software reset also restarts this timer. DHW pause time does
not count toward the configured delay.

Hybrid demand is independent of normal electrical-element demand. Existing
explicit emergency/test auxiliary requests retain their override semantics.
The existing configured dedicated-relay/element-relay routing is retained.
While hybrid is active, Tulip's external distribution circulation is inhibited
as before: the external hybrid installation must provide that circulation.

## Validation and hardware commissioning

Host regressions cover the original 30–35 C bouncing scenario, exact timeout,
target release/restart hysteresis, DHW pause/resume, stale/invalid input release,
OFF/disable/mode changes, delay/target edits and time-counter wrap. Tests also
compile the actual controller/output routines with hardware stubs, covering both
relay routes, legacy element-state isolation, external blocks, fresh sensor
requirements and live heating-curve target. The actual settings producer/parser
tests independently decode HTTP chunking, verify the unchanged legacy/S2 prefix
and new trailer, and reject invalid delays before applying other batch entries.

The final portal checks pass: 32 PHP tests and the production asset build,
covering 0..120, the 60-minute default and switch-only UI availability. The additional
runtime-column migration has been removed. No
database migration, deployment or hardware flashing is part of this change.
The final default-configuration XC32 v4.60 build/relink passes, including HEX/BIN
generation. The interim S2-disabled 0x60000 image uses 496735 program bytes and 68691 static data bytes;
the existing configured heap is unchanged. Existing project compiler warnings
remain (including free-toolchain optimization and unrelated missing prototypes).
No hardware run or 0x40000 bootloader-offset build was performed for this
change. The source/header are registered in MPLAB configurations.xml and
the generated Makefiles have been regenerated.

Deployment order: apply the portal code before installing this firmware, so the
new CSV trailer is accepted. No new runtime log columns are required.
The portal remains compatible with existing firmware; an old report
cannot confirm the new delay. After firmware installation, verify the trailer
before commissioning. No EEPROM reset is necessary.

For commissioning, configure the actual relay route and external circulation,
set the delay temporarily to 1 minute and start below the heating restart band.
Check the settings trailer confirms that value. Keep the target unmet:
UART state should change from 2 to 3 after 60 eligible seconds. Also verify zero
minutes requests assistance immediately. Verify the configured
relay and external heat source, not just its software request. Check that partial
temperature rises and compressor cycling do not release the request; reaching
the target does. Test a DHW diversion and return, OFF, each configured external
block, and sensor loss. Verify Tulip circulation stays inhibited throughout
hybrid assistance, including its periodic anti-seize interval. Restore the
intended production delay afterwards. Existing boiler protections remain the
external installation's responsibility.
