#ifndef S2_COMM_TEST_CONFIG_H
#define S2_COMM_TEST_CONFIG_H
/* Interim release: S2 communication/pairing is compiled out of startup.
 * Keep sources and persisted commissioning for the later S2 release.
 * Set to 1 only for an explicitly enabled S2 build. */
#ifndef TULIP_S2_COMM_TEST_ENABLE
#define TULIP_S2_COMM_TEST_ENABLE 0
#endif
/* Installation configuration: 0 unknown, 1 verified single-phase, 3 three-phase.
 * Never infer a balanced load or single-phase wiring from missing registers. */
#ifndef TULIP_S2_METER_PHASES
#define TULIP_S2_METER_PHASES 0
#endif
/* Read-only heating buffer model. 0 litres means not commissioned.
 * These describe the model only; they never change pump setpoints or limits. */
#ifndef TULIP_S2_BUFFER_VOLUME_LITRES
#define TULIP_S2_BUFFER_VOLUME_LITRES 0u
#endif
/* Temperature bounds are read from active heating control, not configured here. */
#endif
