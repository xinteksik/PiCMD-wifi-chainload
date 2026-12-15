# Two-kernel smoke test

Use a separate FAT32 card. This test package **replaces kernel.img and
config.txt** and does not contain the PiCMD emulator.

1. Run `tools/build-chain-test.ps1 -WriteResults 0`, then
   `tools/verify-chain-test.ps1`.
2. Copy `out/chain-test/` contents to the card root. Set actual credentials
   and country in `WIFIBOOT.TXT`. Keep CHAINLOAD, `/kernel.img`, and HALT.
3. Delete an old `CHAIN-OK.TXT` before each attempt. Move existing `results/`
   aside if you want to check absence easily; disabled logging does not
   delete old results. Keep or back up the existing RTC file for an overwrite test.
4. Boot first on Pi 3B. The loader obtains NTP, commits the RTC file, unmounts
   FAT and jumps to the independent test kernel without a completion LED signal.
5. The second kernel displays `CHAIN PROBE: SECOND KERNEL STARTED`, initializes
   SD again, reads/validates the RTC file, writes and reads back `CHAIN-OK.TXT`,
   and unmounts. Only then does it flash three times, turn the LED off and halt.
6. After completion inspect the card. Require a **new** marker containing
   `CHAIN_PROBE_PASS`, the expected probe build, `SD_REINITIALIZED=YES`,
   `RTC_VALID=YES` and the same time as `PICMD-RTC.TXT`.
   With `WriteResults=0`, there must be no new or changed files in `results/`.
7. Repeat with `WriteResults=1` and a deleted old marker. Require a new
   results run containing started/summary JSON, before/after readback files,
   and an independent fresh probe marker. Existing RTC time should be backed up.

The marker is written by the test kernel, so WriteResults does not disable it.
`handoff_state=PREPARED` alone is not evidence that the target ran. The loader
cannot record target success after its own memory is overwritten.

Repeat cold boots on each board before treating that combination as validated.
Negative tests: missing/invalid kernel must halt; wrong Wi-Fi credentials with
HALT must not boot the probe; network failure must preserve previous RTC time.
With logging disabled, use HDMI/UART for errors. Do not remove power while
files are still being written. Fault-injection tests belong on expendable cards.
