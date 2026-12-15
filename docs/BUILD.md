# Building from this directory

No sibling PiCMD or PoC checkout is needed. The source, FatFs, network drivers,
boot assets and radio firmware are included with their license notices.
Run the following commands in PowerShell 7 from the project root.

Deployment requires an already working
[xlar54/PiCMD](https://github.com/xlar54/PiCMD) installation from branch
[`main`](https://github.com/xlar54/PiCMD/tree/main), commit
[`a6f0a69`](https://github.com/xlar54/PiCMD/commit/a6f0a69) or a later revision
of that branch. Verify the base PiCMD installation before adding this extension;
the self-contained build here does not replace that runtime prerequisite.
See [INSTALL.md](INSTALL.md).

## Requirements

- Arm GNU Toolchain `arm-none-eabi`; verified with 13.3.Rel1 (GCC 13.3.1).
- A native C++11 compiler for host tests; verified with MSYS2 MinGW g++.
- Python 3 for the optional result-collector tests.

Script defaults point to the toolchain installations used during development.
Override them to match your machine:

```powershell
./tools/test.ps1 -Compiler 'C:/msys64/mingw64/bin/g++.exe'
python -m unittest discover -s tests -p test_collect.py
./tools/build.ps1 -Toolchain 'C:/path/to/arm-none-eabi/bin'
./tools/package.ps1
```

The loader build produces `out/loader/wifiboot.img`, a build manifest and a
complete loader card overlay. It copies templates from `config/`; edit the
templates or the destination card, rather than relying on edits to generated
output. The overlay contains **no target kernel.img**. Preserve your PiCMD
binary and data when installing it. See [INSTALL.md](INSTALL.md).

## Standalone chainloading smoke test

```powershell
./tools/build-chain-test.ps1 -WriteResults 0
./tools/verify-chain-test.ps1
```

Both scripts accept `-Toolchain` as above. The smoke build produces
`out/chain-test/` and `dist/WiFiBoot-v0.7-results-chain-test-sd.zip`.
It includes a small **test kernel.img**, not the PiCMD emulator. Test only on
a separate card. Build with `-WriteResults 1` for the diagnostic-file variant.
See [CHAIN-TEST.md](CHAIN-TEST.md).

## Repository layout

| Path | Purpose |
|---|---|
| `src/` | Loader, network/time code, SD/FAT drivers, trampoline and smoke kernel |
| `tests/` | Host tests and original PiCMD RTC reader used only in host tests |
| `config/` | Public configuration templates with placeholder credentials |
| `assets/boot/` | Raspberry Pi boot firmware and license |
| `assets/wlan-firmware/` | Radio firmware, NVRAM profiles and licenses |
| `tools/` | Build, test, packaging and verification scripts |
| `docs/` | Installation, validation, provenance and test procedures |
| `build/`, `out/`, `dist/` | Generated files, excluded from commits |

The runtime `src/` files are identical to the validated v0.7 PoC snapshot.
Packaging and build paths were adapted for this standalone directory, giving
the new build a different source/build hash. Hardware results for previous
hashes do not prove physical execution of the newly packaged binary.

The imported build emits existing vendor/compiler warnings about old C style,
GNU stack notes and an RWX load segment. These remain documented limitations;
the binaries are bare-metal raw images, not hosted ELF executables.

## Preparing a commit

Commit the source tree, configuration templates, assets, licenses and docs.
The supplied `.gitignore` excludes generated binaries, test results under the
generated card stages, Python caches and local configuration files. Do not
commit real credentials, serial numbers, MAC/IP addresses or copied card logs.
No Git commit, remote or publication is created by the build scripts.

`.gitattributes` preserves file bytes so Git checkout cannot silently change
firmware/NVRAM content or invalidate the exact tested-source hash manifests.

Suggested commit title: `Add standalone WiFi/NTP chainloader for PiCMD`.
