# Interim release: S2 inactive, application at 0x60000

S2 sources remain in the project. `TULIP_S2_COMM_TEST_ENABLE` defaults to **0**
in `src/files/s2/s2_comm_test_config.h`. Main startup and polling exclude S2
initialization, session, communication owner and pairing tasks. The communication
owner compiles its existing empty implementations, so no meter observer, thermal
model, pairing workspace or S2 network session starts. Persisted configuration
and credentials are retained, but an EEPROM enable request cannot override this
build-time switch. S2 availability in the settings report is zero.

Cloud logging and the shared network manager remain enabled. S2 pairing/endpoint
commands received from the portal are ignored without causing a logging retry
failure; ordinary settings in the same response are processed. Pairing codes are
not logged and the raw response buffer is cleared. The existing installation
settings/report format is preserved for compatibility.

Both MPLAB configurations use `ROM_ORIGIN=0x60000;ROM_LENGTH=0xA0000`:
application region `[0x60000,0x100000)`. Use only with a bootloader expecting
that application origin. The 0x40000 bootloader variant requires its own build.
The generic linker-script fallback is unchanged; external build systems must
pass the same origin and length explicitly.

To resume S2 development later, explicitly enable the flag and rebuild; no
source files or saved pairing data need to be restored. Nothing is flashed or
deployed as part of this configuration change.

Validation: XC32 relink and HEX/BIN generation passed for the restored 0x60000
configuration. HEX checks verified
the first application byte and vector table at 0x60000, reset handler inside the
application region, valid SRAM stack pointer and no flash records below the
bootloader boundary. ELF/HEX/BIN files are generated under
`tulip_connect.X/dist/default/production/`. Host logging tests cover inactive S2
commands (including duplicate fields), ordinary settings delivery, and unchanged
settings serialization. Startup preprocessing confirms no S2 calls while shared
network management stays enabled. Hybrid control regressions also pass.
