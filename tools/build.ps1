param(
    [string]$Toolchain = 'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\13.3 rel1\bin',
    [ValidateSet('WIFIBOOT','CHAINPROBE')][string]$Variant = 'WIFIBOOT'
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildRelative = 'build/' + $Variant.ToLowerInvariant()
$buildRoot = Join-Path $projectRoot $buildRelative
$stageName = if ($Variant -eq 'WIFIBOOT') { 'out/loader' } else { 'out/chain-test' }
$stageRoot = Join-Path $projectRoot $stageName
New-Item -ItemType Directory -Path $stageRoot -Force | Out-Null
$imageName = if ($Variant -eq 'WIFIBOOT') { 'wifiboot.img' } else { 'kernel.img' }
$compiler = Join-Path $Toolchain 'arm-none-eabi-gcc.exe'
$cppCompiler = Join-Path $Toolchain 'arm-none-eabi-g++.exe'
if (!(Test-Path -LiteralPath $compiler)) { throw "ARM compiler missing: $compiler" }
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
if ($Variant -eq 'WIFIBOOT') {
    foreach ($asset in @('bootcode.bin','start.elf','fixup.dat','LICENCE.broadcom')) {
        Copy-Item -LiteralPath (Join-Path $projectRoot ('assets/boot/' + $asset)) -Destination $stageRoot -Force
    }
    Copy-Item -LiteralPath (Join-Path $projectRoot 'assets/wlan-firmware') -Destination $stageRoot -Recurse -Force
    foreach ($config in @('config.txt','WIFIBOOT.TXT')) {
        Copy-Item -LiteralPath (Join-Path $projectRoot ('config/' + $config)) -Destination $stageRoot -Force
    }
    foreach ($notice in @('LICENSE','THIRD-PARTY.md')) {
        Copy-Item -LiteralPath (Join-Path $projectRoot $notice) -Destination $stageRoot -Force
    }
}
$inputFiles = @(Get-ChildItem -LiteralPath (Join-Path $projectRoot 'src') -Recurse -File | Sort-Object FullName)
$inputFiles += Get-Item -LiteralPath (Join-Path $projectRoot 'linker.ld'), $PSCommandPath
if (Test-Path -LiteralPath (Join-Path $stageRoot 'config.txt')) { $inputFiles += Get-Item -LiteralPath (Join-Path $stageRoot 'config.txt') }
$hashLines = foreach ($inputFile in $inputFiles) {
    $relative = [IO.Path]::GetRelativePath($projectRoot, $inputFile.FullName).Replace('\', '/')
    "$relative $((Get-FileHash -LiteralPath $inputFile.FullName -Algorithm SHA256).Hash.ToLowerInvariant())"
}
$sha = [Security.Cryptography.SHA256]::Create()
$sourceHash = [Convert]::ToHexString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($hashLines -join "`n")))).ToLowerInvariant()
$buildId = $(if ($Variant -eq 'WIFIBOOT') { 'v0.7-wifiboot-results-' } else { 'v0.7-chain-probe-' }) + $sourceHash.Substring(0,12)
@("#define POC_BUILD_ID `"$buildId`"", "#define POC_SOURCE_SHA256 `"$sourceHash`"") | Set-Content -LiteralPath (Join-Path $buildRoot 'build_info.h') -Encoding ascii
$flags = @('-march=armv8-a+crc','-mtune=cortex-a53','-mfpu=crypto-neon-fp-armv8','-mfloat-abi=hard','-marm','-mno-unaligned-access','-DRPI3=1','-DRASPPI=3','-O2','-g','-Wall','-Wextra','-Wno-unused-parameter','-Wno-unused-variable','-Wno-unused-but-set-variable','-ffunction-sections','-fdata-sections','-fno-builtin','-fno-delete-null-pointer-checks','-fsigned-char','-DNDEBUG')
if ($Variant -eq 'WIFIBOOT') { $flags += '-DWIFIBOOT_LOADER=1' }
$includes = @('-Isrc','-Isrc/rpi','-Isrc/network','-Isrc/fatfs','-Isrc/ui',('-I' + $buildRelative))
$sources = @('src/rpi/armc-start.S','src/rpi/armc-cstartup.c','src/rpi/armc-cstubs.c','src/rpi/armc-cppstubs.cpp','src/rpi/exception.c','src/rpi/cache.c','src/rpi/rpi-aux.c','src/rpi/rpi-gpio.c','src/rpi/rpi-mailbox.c','src/rpi/rpi-mailbox-interface.c','src/rpi/emmc.cpp','src/rpi/diskio.cpp','src/fatfs/ff.cpp','src/ui/xga_font_data.c')
$sources += Get-ChildItem -LiteralPath (Join-Path $projectRoot 'src/network') -Filter '*.cpp' | ForEach-Object { 'src/network/' + $_.Name }
$mainSource = if ($Variant -eq 'CHAINPROBE') { 'src/chain_probe.cpp' } else { 'src/main.cpp' }
$sources += @($mainSource,'src/platform.cpp','src/config.cpp','src/calendar.cpp','src/net_client.cpp','src/firmware.cpp','src/json.cpp','src/radio_profile.cpp','src/indicator.cpp','src/completion.cpp')
$sources += 'src/result_files.cpp'
$sources += @('src/boot_config.cpp','src/rtc_file.cpp','src/rtc_fatfs.cpp')
if ($Variant -eq 'WIFIBOOT') { $sources += @('src/chainload.cpp','src/chain_image.cpp','src/chain_stub.S') }
$objects = @()
Push-Location $projectRoot
try {
    foreach ($source in $sources) {
        $object = $buildRelative + '/' + ($source -replace '[/.]', '_') + '.o'
        $objects += $object
        Write-Host "Compiling $source"
        if ($source.EndsWith('.cpp')) { & $cppCompiler @flags @includes '-std=c++11' '-fno-exceptions' '-fno-rtti' '-fno-threadsafe-statics' '-c' $source '-o' $object }
        else { & $compiler @flags @includes '-c' $source '-o' $object }
        if ($LASTEXITCODE -ne 0) { throw "Compile failed: $source" }
    }
    $elfPath = $buildRelative + '/kernel.elf'
    & $compiler @flags '-nostartfiles' '-Wl,--gc-sections' "-Wl,-Map=$buildRelative/kernel.map" '-T' 'linker.ld' @objects '-o' $elfPath
    if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
    $imagePath = Join-Path $stageRoot $imageName
    & (Join-Path $Toolchain 'arm-none-eabi-objcopy.exe') '-O' 'binary' $elfPath $imagePath
    if ($LASTEXITCODE -ne 0) { throw 'objcopy failed' }
    & (Join-Path $Toolchain 'arm-none-eabi-size.exe') $elfPath
    $manifest = [ordered]@{build_id=$buildId;source_sha256=$sourceHash;application=$Variant;image=$imageName;target='Pi 3B / 3A+ / 3B+ / Zero 2 W; new build hardware verification pending';compiler=(& $compiler --version | Select-Object -First 1);kernel_sha256=(Get-FileHash -LiteralPath $imagePath -Algorithm SHA256).Hash.ToLowerInvariant()}
    $manifestName = if ($Variant -eq 'CHAINPROBE') { 'probe-manifest.json' } else { 'build-manifest.json' }
    $manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $stageRoot $manifestName) -Encoding utf8
    Write-Host "Built $buildId -> $stageName/$imageName"
} finally { Pop-Location }
