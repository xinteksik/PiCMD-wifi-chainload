# Installing the WiFiBoot extension for PiCMD

## Required base installation

First install and verify a working
[xlar54/PiCMD](https://github.com/xlar54/PiCMD) installation from branch
[`main`](https://github.com/xlar54/PiCMD/tree/main), using commit
[`a6f0a69`](https://github.com/xlar54/PiCMD/commit/a6f0a69) or a later revision
of that branch. Confirm that PiCMD boots and works with your Raspberry Pi,
CMD boot ROM and disk images before adding WiFiBoot. This working PiCMD
installation is a prerequisite: WiFiBoot is an add-on to it.

## Add WiFiBoot

WiFiBoot runs first, writes local network time to `/PICMD-RTC.TXT`, and starts
your PiCMD `kernel.img`. The target must include the PiCMD PR #30 RTC-file
reader and use the supported ARM32 entry profile. The user has confirmed
startup of the actual PiCMD and loading of the saved time into its RTC.
The board and exact builds for that integration run were not recorded;
see [VALIDATION.md](VALIDATION.md) for the evidence and its limits.

1. Back up the entire FAT32 card, especially `config.txt`, `options.txt`,
   `kernel.img`, the ROM, disk images and any existing RTC file.
2. Build with `tools/build.ps1`, then run `tools/package.ps1`. Extract the
   loader archive into the card root. This archive deliberately has no
   `kernel.img`, ROM, disk image or `options.txt`.
3. Keep your compatible target PiCMD binary at `/kernel.img`. The loader
   archive supplies `config.txt` selecting `wifiboot.img`, ARM32 and load
   address `0x01f00000`. Merge any board-specific settings you require.
4. Edit `/WIFIBOOT.TXT`: set Wi-Fi credentials, actual country code, NTP IPv4
   address, UTC offset and DST rule. Leave `NextKernel = /kernel.img` and
   `NextKernelProfile = PICMD_ARM32`.
5. Disable PiCMD's own network sync in its separate `options.txt`:
   `WiFiEnabled = 0` and empty `NTPServer`. The RTC reader must still run.
   WiFiBoot and PiCMD must agree that `/PICMD-RTC.TXT` contains local time.
6. Boot on a tested board. For diagnostics use `WriteResults = 1`; to avoid
   the results directory use `0`. Changing this setting does not disable
   RTC-file writes, backups, validation or chainloading.

`OnSyncFailure = HALT` stops on network failure. Use `BOOT_NEXT` only if you
want PiCMD to boot with the previous RTC snapshot or its own default clock.
Storage/configuration/image errors always stop the loader. Errors are visible
on HDMI/UART; invalid configuration produces no results files.

There is **no safe-to-remove-power LED signal before PiCMD starts**. Once
PiCMD runs it may be writing disk images. The three-flash completion signal
belongs only to loader `TEST` mode and the separate smoke-test kernel.

Rollback: restore the previous firmware `config.txt`, or select the original
`kernel.img` directly with the architecture/address its original setup used.
The loader does not alter PiCMD source or disk images.

For supported boards, radio bands and security requirements, read the root
[README](../README.md). For a test card that includes a small replacement
kernel, use [CHAIN-TEST.md](CHAIN-TEST.md) instead of this installation overlay.
