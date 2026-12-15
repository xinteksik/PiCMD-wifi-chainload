param([string]$Toolchain = 'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\13.3 rel1\bin')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
Push-Location $projectRoot
try {
    $stage=Join-Path $projectRoot 'out/chain-test'
    $loader=Get-Content (Join-Path $stage 'build-manifest.json') -Raw | ConvertFrom-Json
    $probe=Get-Content (Join-Path $stage 'probe-manifest.json') -Raw | ConvertFrom-Json
    foreach($manifest in @($loader,$probe)) {
        $image=Join-Path $stage $manifest.image
        if((Get-FileHash -LiteralPath $image -Algorithm SHA256).Hash.ToLowerInvariant() -ne $manifest.kernel_sha256){throw "Image hash mismatch: $image"}
        $bytes=[IO.File]::ReadAllBytes($image)
        $reset=[BitConverter]::ToUInt32($bytes,32)
        if($bytes.Length -lt 64 -or $bytes.Length -gt 16MB -or ($bytes.Length%4) -or [BitConverter]::ToUInt32($bytes,0) -ne 0xe59ff018L -or ($reset%4) -or $reset -lt 0x1f00040 -or $reset -ge (0x1f00000+$bytes.Length)){throw "Invalid ARM32 vector image: $image"}
    }
    foreach($variant in @('wifiboot','chainprobe')) {
        $elf="build/$variant/kernel.elf"
        $undefined=& (Join-Path $Toolchain 'arm-none-eabi-nm.exe') '-u' $elf
        if($LASTEXITCODE -ne 0 -or $undefined){throw "Unresolved symbols: $elf"}
        $symbols=& (Join-Path $Toolchain 'arm-none-eabi-nm.exe') '-n' $elf
        if($LASTEXITCODE -ne 0 -or !($symbols -match '^01f00000 T _start$')){throw "Wrong entry: $elf"}
        $endLine=@($symbols -match ' B __end__$')[0]
        $end=[Convert]::ToUInt32(($endLine -split '\s+')[0],16)
        if($end -ge 0x04000000){throw "Loader overlaps staging RAM: $elf"}
    }
    $config=Get-Content (Join-Path $stage 'config.txt') -Raw
    $options=Get-Content (Join-Path $stage 'WIFIBOOT.TXT') -Raw
    if($config -notmatch '(?m)^kernel=wifiboot.img\s*$' -or $config -notmatch '(?m)^kernel_address=0x1f00000\s*$' -or $config -notmatch '(?m)^arm_64bit=0\s*$'){throw 'Incorrect firmware boot configuration'}
    foreach($entry in @('BootMode\s*=\s*CHAINLOAD','NextKernel\s*=\s*/kernel.img','OnSyncFailure\s*=\s*HALT','WriteResults\s*=\s*[01]')) {
        if($options -notmatch "(?m)^$entry\s*$"){throw "Wrong test setting: $entry"}
    }
    $freeze=Get-Content docs/network-freeze-v04.json -Raw | ConvertFrom-Json
    foreach($file in $freeze.files){if((Get-FileHash -LiteralPath $file.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $file.sha256){throw "Network driver changed: $($file.path)"}}
    $snapshot=Get-Content docs/source-snapshot.json -Raw | ConvertFrom-Json
    foreach($file in $snapshot.files){if((Get-FileHash -LiteralPath $file.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $file.sha256){throw "Runtime source changed: $($file.path)"}}
    $assets=Get-Content assets-manifest.json -Raw | ConvertFrom-Json
    foreach($file in $assets.files){if((Get-FileHash -LiteralPath $file.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $file.sha256){throw "Asset changed: $($file.path)"}}
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive=[IO.Compression.ZipFile]::OpenRead((Join-Path $projectRoot 'dist/WiFiBoot-v0.7-results-chain-test-sd.zip'))
    try {
        foreach($entry in $archive.Entries) {
            if($entry.FullName -match '(^|[\\/])(results|CHAIN-OK.TXT|PICMD-RTC.TXT)([\\/]|$)'){throw "Test results in archive: $($entry.FullName)"}
        }
        foreach($name in @('wifiboot.img','kernel.img','config.txt','WIFIBOOT.TXT','README-CHAIN-TEST.md','build-manifest.json','probe-manifest.json','LICENSE','THIRD-PARTY.md')) {
            $entry=$archive.GetEntry($name);if(!$entry){throw "Missing package file: $name"}
            $stream=$entry.Open();$sha=[Security.Cryptography.SHA256]::Create()
            try{$hash=[Convert]::ToHexString($sha.ComputeHash($stream)).ToLowerInvariant()}finally{$stream.Dispose();$sha.Dispose()}
            if($hash -ne (Get-FileHash -LiteralPath (Join-Path $stage $name) -Algorithm SHA256).Hash.ToLowerInvariant()){throw "Package differs from stage: $name"}
        }
        foreach($file in $assets.files) {
            $name=$file.path -replace '^assets/boot/', '' -replace '^assets/', ''
            $entry=$archive.GetEntry($name);if(!$entry){throw "Missing package asset/license: $name"}
            $stream=$entry.Open();$sha=[Security.Cryptography.SHA256]::Create()
            try{$hash=[Convert]::ToHexString($sha.ComputeHash($stream)).ToLowerInvariant()}finally{$stream.Dispose();$sha.Dispose()}
            if($hash -ne $file.sha256){throw "Package asset differs: $name"}
        }
    } finally {$archive.Dispose()}
    Write-Host "PASS: images, entry points, RAM, hashes, configuration, archive; network drivers match the tested baseline"
    Write-Host "Loader $($loader.build_id); probe $($probe.build_id). This build still needs hardware verification."
} finally {Pop-Location}
