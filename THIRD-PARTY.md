# Third-party code and assets

The project is distributed under the root GPL-3.0 license, subject to the
separate notices retained in imported source and firmware. Do not remove them.

- Network, board and FatFs integration derived from radius75/PiCMD, branch
  `ntp`, commit `fbe362d6648783f1bbfe943faf3205e89abb339d`:
  <https://github.com/radius75/PiCMD>. `vendor-manifest.json` records upstream
  import paths and hashes; modified current source may differ from that baseline.
- Boot/platform code retains Brian Sidebotham's Raspberry Pi bare-metal
  tutorial notices: <https://github.com/BrianSidebotham/arm-tutorial-rpi>.
- Cache, startup, GPIO and related code retain PiTubeDirect attribution,
  including David Banks and contributors: <https://github.com/hoglet67/PiTubeDirect>.
- SD controller code retains John Cronin / R Stange attribution.
- FatFs R0.12b retains ChaN's embedded license: <http://elm-chan.org/fsw/ff/00index_e.html>.
- VGA font source retains FFmpeg LGPL-2.1-or-later notices:
  <https://github.com/FFmpeg/FFmpeg>.
- The RTC72421 and exact LoadRtcTime reference under `tests/reference/` are
  from PiCMD, with provenance hashes. They are linked into host tests only,
  never the loader or smoke-test ARM image.
- `assets/boot/` and `assets/wlan-firmware/` were copied from the tested PoC
  distribution derived from the above PiCMD checkout. Broadcom, Cypress and
  Synaptics binary licenses are included alongside the assets. Root GPL terms
  do not replace these firmware licenses. `assets-manifest.json` records the
  distributed asset hashes.

The original xinteksik/PiCMD branch `feature/ntp-sync-wifi` was used as the known
working Pi 3B implementation during driver comparison:
<https://github.com/xinteksik/PiCMD/tree/feature/ntp-sync-wifi>.
This extension contains neither a CMD boot ROM nor user disk images.
