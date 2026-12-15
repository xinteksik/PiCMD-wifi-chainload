# WiFiBoot: a Wi-Fi/NTP boot extension for PiCMD

WiFiBoot runs before PiCMD. It connects through the Raspberry Pi's onboard
Wi-Fi, obtains network time, writes `/PICMD-RTC.TXT`, closes the filesystem,
and starts a separate ARM32 kernel. PiCMD can restore its emulated clock from
this file without including the Wi-Fi stack in the emulator.

This is bare-metal software. Raspberry Pi OS and Linux services are not used.
The target PiCMD must include the RTC file reader introduced by PR #30. The
loader does not supply the CMD boot ROM, disk images, or the PiCMD emulator.

Start with [build instructions](docs/BUILD.md), then use either the
[PiCMD installation guide](docs/INSTALL.md) or the separate
[two-kernel smoke test](docs/CHAIN-TEST.md). The [validation record](docs/VALIDATION.md)
states which claims have hardware evidence. See [third-party notices](THIRD-PARTY.md)
for source and firmware licenses.

## Board support and validation

Hardware capability and tested software behavior are different. The table
below describes the current implementation and recorded hardware tests.

| Raspberry Pi | Onboard Wi-Fi hardware | Wi-Fi/NTP validation | Second-kernel validation |
|---|---|---|---|
| 3 Model B | 2.4 GHz, 802.11n | Passed on hardware | One successful v0.6 smoke-kernel run |
| 3 Model A+ | 2.4/5 GHz, 802.11b/g/n/ac | Passed on hardware | Pending |
| 3 Model B+ | 2.4/5 GHz, 802.11b/g/n/ac | Profile implemented; hardware test pending | Pending |
| Zero 2 W | 2.4 GHz, 802.11b/g/n | Passed on hardware | Pending |

The Zero 2 W profile handles the SYN43436S and SYN43436P firmware variants;
this does not mean every board/radio revision has been physically tested.
Zero W/ARMv6 is deferred. Pi 4, Pi 400, Pi 5, USB Wi-Fi adapters and Ethernet
are not supported by this build. A working loader does not establish that
the target PiCMD itself supports the same board.

Radio specifications: [Pi 3B](https://www.raspberrypi.com/news/raspberry-pi-product-series-explained/),
[Pi 3A+](https://www.raspberrypi.com/products/raspberry-pi-3-model-a-plus/),
[Pi 3B+](https://www.raspberrypi.com/products/raspberry-pi-3-model-b-plus/),
[Zero 2 W](https://www.raspberrypi.com/documentation/computers/zero.html).
The recorded tests do not establish 5 GHz, DFS, channel-width, throughput,
or every regulatory-domain combination. The firmware selects the connection;
there is currently no configuration option for a fixed band or channel.

## Network requirements

- Infrastructure access point with WPA2-Personal/PSK and AES/CCMP.
- SSID of 1–32 bytes and passphrase of 8–63 bytes.
- WPA3-only, enterprise/802.1X, open/WEP networks and mandatory protected
  management frames are not supported by the implemented association path.
- IPv4 DHCP must be available. The loader uses DHCP, ARP and NTP over UDP/123.
- `NTPServer` must be a numeric IPv4 address. DNS, IPv6, captive portal login,
  static-IP configuration, Bluetooth networking and continuous resync are absent.
- Set `WiFiCountry` to the actual two-letter uppercase country code.

Use a 2.4 GHz WPA2-Personal access point as the common test network for all
listed boards. This configuration still needs validation with each router
and board. Wi-Fi credentials are stored in plaintext on the card; passwords
are not included in the diagnostic JSON.

## Installation alongside PiCMD

1. Back up the card. Keep PiCMD's `options.txt`, ROM and disk-image files.
2. Install `wifiboot.img`, the appropriate boot assets and `wlan-firmware/`.
   Keep the target PiCMD binary as `kernel.img`.
3. Configure the Raspberry Pi firmware to start the loader:

   ```ini
   arm_64bit=0
   kernel=wifiboot.img
   kernel_address=0x1f00000
   force_turbo=1
   ```

4. Configure the loader in `WIFIBOOT.TXT` separately from PiCMD:

   ```ini
   ConfigVersion = 1
   BootMode = CHAINLOAD
   WriteResults = 0
   WiFiEnabled = 1
   WiFiSSID = SSID
   WiFiPassword = Password
   WiFiCountry = CZ
   NTPServer = 162.159.200.1
   UTCOffsetMinutes = 60
   DSTOffset = 60
   DSTRule = EU
   wifiSdioTest = 0
   TimeOutputFile = /PICMD-RTC.TXT
   TimeOutputFormat = PICMD_RTC
   NextKernel = /kernel.img
   NextKernelProfile = PICMD_ARM32
   OnSyncFailure = HALT
   ```

   Replace the credentials and country. For Poland use `PL`, for example.
   Choose offsets and daylight-saving rules for the installation location.
5. In the target PiCMD's `options.txt`, disable its own Wi-Fi/NTP path with
   `WiFiEnabled = 0` and an empty `NTPServer`. The target must read the RTC
   file without applying the UTC offset a second time.

The distributed chain-test archive includes a **smoke-test kernel.img**,
not PiCMD. Do not copy that file over a real PiCMD installation accidentally.
Full integration with the actual PiCMD emulator still needs a hardware test.

## Time, diagnostics and failure handling

The time file is exactly 23 bytes, no BOM: `YYYY-MM-DD HH:MM:SS W\r\n`.
It contains local time; Sunday is 0 and supported years are 1980–2079.
The loader compensates for elapsed time since the NTP reply before writing.
The file is a snapshot: startup time between writing and PiCMD reading it is
not compensated by the existing PiCMD file format.

`WriteResults = 0` disables creation and modification of `results/`, including
started/summary JSON and before/after SD test files. Existing results are left
untouched. NTP, RTC-file validation/recovery, RTC output and chainloading remain
active. `1`, or omitting the option, enables diagnostics. Only `0` and `1` are
accepted; duplicate options are errors. Configuration is fully validated before
any diagnostic write. Invalid configuration is reported on HDMI/UART only.

Wi-Fi/NTP failure preserves the previous time. `OnSyncFailure = HALT` stops;
`BOOT_NEXT` permits the validated target to boot after network failure, using
the previous time or its own default clock. Disabling Wi-Fi skips synchronization.
Storage, configuration, target-image or unresolved RTC-recovery errors stop the
loader. A stale RTC file cannot tell how long the board was powered off.

Time replacement uses `.WBT` temporary and `.WBB` backup files with readback
and recovery. FAT is not transactional. Recovery on a full card may consume
the backup by renaming it back to the target.

## Kernel interface and test signals

`PICMD_ARM32` accepts a raw AArch32 vector image linked at `0x01F00000`,
64 bytes to 16 MiB, length divisible by four, with a matching reset vector.
The loader verifies available ARM RAM and stages the image at 64 MiB.
It uses a stack-free trampoline at 8 MiB to clean caches, disable MMU/cache,
copy the image and enter it with r0–r2 zero. It does not provide Linux
DTB/ATAGS, ELF loading or ARM64 entry. Passing the vector check alone cannot
prove that an arbitrary `kernel.img` is compatible.

`BootMode = TEST` writes time and then performs the completion LED signal.
`CHAINLOAD` gives no safe-to-remove-power signal before starting the target.
The target owns the hardware afterward and may be writing to the card.

The smoke kernel creates `CHAIN-OK.TXT` only after a fresh SD initialization,
RTC-file validation, marker write/readback and filesystem unmount. Delete an
old marker before each test. It emits the LED completion signal after these
operations. The smoke marker is independent of `WriteResults`.
`handoff_state = PREPARED` in the loader log alone does not prove target startup.

The v0.7 WriteResults change passed host tests and was reported as working by
the user. This standalone source package changes build paths and therefore
has a new build hash; it requires its own hardware check before release.
