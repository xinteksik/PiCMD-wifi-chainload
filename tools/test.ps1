param([string]$Compiler = 'C:\msys64\mingw64\bin\g++.exe')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
New-Item -ItemType Directory -Path (Join-Path $projectRoot 'build') -Force | Out-Null
Push-Location $projectRoot
try {
    & $Compiler '-std=c++11' '-O1' '-g' '-Wall' '-Wextra' '-Werror' '-Isrc' '-Isrc/rpi' '-Isrc/network' 'tests/test_main.cpp' 'src/config.cpp' 'src/calendar.cpp' 'src/net_client.cpp' 'src/firmware.cpp' 'src/json.cpp' 'src/radio_profile.cpp' 'src/network/sha1.cpp' '-o' 'build/host-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'Host test compilation failed'}
    & '.\build\host-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'Host tests failed'}
    & $Compiler '-std=c++11' '-O1' '-g' '-Wall' '-Wextra' '-Werror' '-DPOC_BRCM_TEST' '-Itests' '-Isrc' '-Isrc/rpi' '-Isrc/network' 'tests/test_brcm.cpp' 'src/network/brcm_chip.cpp' '-o' 'build/brcm-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'Firmware bootstrap test compilation failed'}
    & '.\build\brcm-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'Firmware bootstrap tests failed'}
    & $Compiler '-std=c++11' '-O1' '-g' '-Wall' '-Wextra' '-Werror' '-Isrc' 'tests/test_completion.cpp' 'src/completion.cpp' 'src/indicator.cpp' '-o' 'build/completion-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'Completion test compilation failed'}
    & '.\build\completion-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'Completion tests failed'}
    & $Compiler '-std=c++11' '-O1' '-g' '-Wall' '-Wextra' '-Werror' '-Isrc' '-Isrc/rpi' '-Isrc/network' 'tests/test_wifiboot.cpp' 'src/chain_image.cpp' 'src/boot_config.cpp' 'src/config.cpp' 'src/calendar.cpp' 'src/net_client.cpp' 'src/rtc_file.cpp' '-o' 'build/wifiboot-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'WiFiBoot tests compile failed'}
    & '.\build\wifiboot-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'WiFiBoot tests failed'}
    & $Compiler '-std=c++11' '-O1' '-g' '-Wall' '-Wextra' '-Werror' '-Wno-implicit-fallthrough' '-Wno-unused-parameter' '-Itests/rtc_shim' '-Isrc' '-Isrc/rpi' '-Isrc/network' '-Isrc/fatfs' 'tests/test_rtc_fatfs.cpp' 'tests/reference/picmd-rtc/rtc72421.cpp' 'src/result_files.cpp' 'src/rtc_fatfs.cpp' 'src/rtc_file.cpp' 'src/boot_config.cpp' 'src/config.cpp' 'src/calendar.cpp' 'src/net_client.cpp' 'src/fatfs/ff.cpp' '-o' 'build/rtc-fatfs-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'FatFs integration tests compile failed'}
    & '.\build\rtc-fatfs-tests.exe'
    if($LASTEXITCODE -ne 0){throw 'FatFs integration tests failed'}
} finally { Pop-Location }
