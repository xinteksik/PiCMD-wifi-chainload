$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
$stage=Join-Path $projectRoot 'out/loader'
$manifest=Get-Content -LiteralPath (Join-Path $stage 'build-manifest.json') -Raw | ConvertFrom-Json
if($manifest.application -ne 'WIFIBOOT'){throw 'Build the loader first.'}
if((Get-FileHash -LiteralPath (Join-Path $stage 'wifiboot.img') -Algorithm SHA256).Hash.ToLowerInvariant() -ne $manifest.kernel_sha256){throw 'Image hash mismatch.'}
foreach($name in @('results','PICMD-RTC.TXT','PICMD-RTC.TXT.WBT','PICMD-RTC.TXT.WBB','CHAIN-OK.TXT','kernel.img')) {
    if(Test-Path -LiteralPath (Join-Path $stage $name)){throw "Unexpected target/test output in loader stage: $name"}
}
Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/INSTALL.md') -Destination (Join-Path $stage 'INSTALL.md') -Force
$dist=Join-Path $projectRoot 'dist'
New-Item -ItemType Directory -Path $dist -Force | Out-Null
$archive=Join-Path $dist 'WiFiBoot-v0.7-loader-sd.zip'
Compress-Archive -LiteralPath @(Get-ChildItem -LiteralPath $stage -Force | ForEach-Object FullName) -DestinationPath $archive -Force
"$((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($archive))" | Set-Content -LiteralPath ($archive+'.sha256') -Encoding ascii
Write-Host "Loader package (target kernel not included): $archive"
