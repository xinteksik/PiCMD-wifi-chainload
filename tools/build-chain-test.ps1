param([string]$Toolchain = 'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\13.3 rel1\bin', [ValidateSet('0','1')][string]$WriteResults='0')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
$stage=Join-Path $projectRoot 'out/chain-test'
New-Item -ItemType Directory -Path $stage -Force | Out-Null
& (Join-Path $PSScriptRoot 'build.ps1') -Toolchain $Toolchain -Variant WIFIBOOT
foreach($name in @('wifiboot.img','build-manifest.json','config.txt','WIFIBOOT.TXT','bootcode.bin','start.elf','fixup.dat','LICENCE.broadcom','wlan-firmware','LICENSE','THIRD-PARTY.md')) {
    Copy-Item -LiteralPath (Join-Path $projectRoot ('out/loader/'+$name)) -Destination $stage -Recurse -Force
}
$config=Get-Content -LiteralPath (Join-Path $stage 'WIFIBOOT.TXT') -Raw
$config=$config -replace '(?m)^BootMode\s*=.*$', 'BootMode = CHAINLOAD'
$config=$config -replace '(?m)^WriteResults\s*=.*$', ('WriteResults = '+$WriteResults)
$config=$config -replace '(?m)^NextKernel\s*=.*$', 'NextKernel = /kernel.img'
if($config -notmatch '(?m)^NextKernel\s*='){$config+="`r`nNextKernel = /kernel.img`r`n"}
$config=$config -replace '(?m)^OnSyncFailure\s*=.*$', 'OnSyncFailure = HALT'
$config=$config -replace '(?m)^//.*CHAINLOAD.*$', '// CHAINLOAD starts the separate test kernel.img after time is saved.'
Set-Content -LiteralPath (Join-Path $stage 'WIFIBOOT.TXT') -Value $config -Encoding ascii
& (Join-Path $PSScriptRoot 'build.ps1') -Toolchain $Toolchain -Variant CHAINPROBE
Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/CHAIN-TEST.md') -Destination (Join-Path $stage 'README-CHAIN-TEST.md') -Force
$dist=Join-Path $projectRoot 'dist'
New-Item -ItemType Directory -Path $dist -Force | Out-Null
$archive=Join-Path $dist 'WiFiBoot-v0.7-results-chain-test-sd.zip'
foreach($unexpected in @('results','CHAIN-OK.TXT','PICMD-RTC.TXT')) {
    if(Test-Path -LiteralPath (Join-Path $stage $unexpected)){throw "Test output in stage: $unexpected"}
}
Compress-Archive -LiteralPath @(Get-ChildItem -LiteralPath $stage -Force | ForEach-Object FullName) -DestinationPath $archive -Force
"$((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($archive))" | Set-Content -LiteralPath ($archive+'.sha256') -Encoding ascii
Write-Host "Chain test package: $archive"
