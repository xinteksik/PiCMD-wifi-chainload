# Validation record

Recorded on 2026-12-15. Distinguish shared source tests, physically observed
builds, user reports, and this standalone packaging.

## Host tests

The v0.7 snapshot passed 2,634 checks: 600 protocol/helper checks, 450 firmware
bootstrap checks, 32 completion/LED checks, 183 configuration/calendar/recovery
checks, and 1,369 real FAT16/FAT32 integration checks. Python result collection
has two additional tests.

The FatFs tests use memory-backed volumes, actual RTC-file replacement and the
original PiCMD PR #30 reader/RTC72421. They exercise full-volume failures,
interrupted writes, recovery, DST, weekday/year bounds and result-file modes.
Disabled results cause zero block-device I/O even on a full volume; enabled
results create JSON and readback files. RTC writes remain independent.

## Hardware evidence from the original PoC

| Board | Build/feature | Recorded result |
|---|---|---|
| Pi 3B | v0.4 Wi-Fi/NTP and completion | 2/2 PASS |
| Pi 3A+ | v0.4 Wi-Fi/NTP and completion | 3/3 PASS |
| Zero 2 W | v0.4 Wi-Fi/NTP and completion | 4/4 PASS |
| Pi 3B | v0.5 RTC-file TEST mode | 2/2 PASS |
| Pi 3B | v0.6 independent-kernel handoff | 1/1 PASS |

Pi 3B+ is not hardware-verified and is excluded from the verified-support
table. No per-board chainloading result is established for Pi 3A+ or Zero 2 W.
These counts apply to the listed versions and must not be extrapolated to
all supported code profiles, radio revisions or later binaries.

The v0.6 loader was `v0.6-wifiboot-chain-29020238579f`, probe
`v0.6-chain-probe-8bf58047b302`, Pi 3B revision 00a02082. The loader prepared
handoff at 6248 ms; a fresh marker from the second kernel confirmed SD
reinitialization and valid RTC time `2026-12-15 14:54:03 2` (23 bytes with CRLF).
The earlier configuration error used a v0.5 loader and is not a v0.6 failure.

The v0.7 WriteResults change was subsequently reported as working by the user
("seems OK"). No fresh raw card logs were supplied with that confirmation,
so this report is not counted as another measured run or per-model result.

## Standalone packaging

The `src/` contents were copied without changes from v0.7. Build scripts and
asset/configuration locations were reorganized to remove sibling-directory
dependencies. New output hashes require fresh hardware testing before release.
The network driver baseline is recorded in `network-freeze-v04.json`.

Standalone verification passed: all 85 runtime source files matched the v0.7
snapshot; 2,634 host checks and two Python tests passed; loader and probe ARM
builds, entry addresses, RAM bounds, source/asset hashes and packaged files
were verified. The installation overlay was checked to exclude `kernel.img`
and `options.txt` and to include licenses and the installation guide.

Generated loader: `v0.7-wifiboot-results-127886437742`, SHA256
`f990fae89cde7d3b7a582cc6e8134cdd293a40b0e20f1a532ec8b995732c55b6`.
Generated probe: `v0.7-chain-probe-c4089ef762cb`, SHA256
`13a4c4d723c69adc6514fe939ebbeb78d50dc288b4d6e30e8b671e38fd3a4bc2`.

## Actual PiCMD integration: user-confirmed

After the smoke-kernel tests, the user confirmed that WiFiBoot starts the
actual PiCMD emulator and separately confirmed that the saved time was loaded
into PiCMD's RTC. This is a reported successful end-to-end
Wi-Fi/NTP → time file → PiCMD startup → RTC restore test.

The board, loader/target build hashes, number of attempts, observation method
and clock error were not supplied for this run. No raw integration log was
provided. Do not infer a per-board count or verification through IEC from this
report. The measured smoke-test counts above remain unchanged.

5 GHz operation, repeated handoffs across all boards, quantitative RTC accuracy
and power-loss FAT behavior still require further validation. Zero W is deferred.
Private raw card logs are intentionally excluded from this commit-ready tree.
