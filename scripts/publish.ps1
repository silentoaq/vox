param(
  [Parameter(Mandatory)] [string] $Version,
  [Parameter(Mandatory)] [string] $Setup,
  [Parameter(Mandatory)] [string] $MacZip,
  [Parameter(Mandatory)] [string] $Dmg
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$bucket = 'vox-releases'
$root = Split-Path -Parent $PSScriptRoot
$utf8 = New-Object Text.UTF8Encoding $false
foreach ($name in @('UPDATE_KEY', 'AWS_ACCESS_KEY_ID', 'AWS_SECRET_ACCESS_KEY', 'AWS_ENDPOINT_URL', 'GH_TOKEN', 'GITHUB_REPOSITORY', 'GITHUB_SHA')) {
  if (-not [Environment]::GetEnvironmentVariable($name)) { throw "$name 沒設" }
}

if ((Get-Content (Join-Path $root 'CMakeLists.txt') -Raw) -notmatch 'set\(VOX_UPDATE_URL "([^"]+)"') { throw 'CMakeLists.txt 裡找不到 VOX_UPDATE_URL' }
$updateUrl = $Matches[1]
if ($updateUrl -notmatch '/latest$') { throw "VOX_UPDATE_URL 要以 /latest 結尾：$updateUrl" }
$filesUrl = $updateUrl -replace '/latest$', '/files'
if ((Get-Content (Join-Path $PSScriptRoot 'deps.ps1') -Raw) -notmatch "\`$modelHash\s*=\s*'([0-9a-f]{64})'") { throw 'deps.ps1 裡找不到模型檔的 sha256' }
$modelHash = $Matches[1]

function Read-R2Json([string] $Key) {
  aws s3 cp "s3://$bucket/$Key" - | Out-String | ConvertFrom-Json
}

function Send-R2([string] $File, [string] $Key, [string] $CacheControl) {
  aws s3 cp $File "s3://$bucket/$Key" --cache-control $CacheControl --no-progress
}

$previousBlobs = @((Read-R2Json 'latest/update.json').installer.sha256, (Read-R2Json 'latest/mac.json').archive.sha256)
$legacyBlobs = @((Read-R2Json 'latest/manifest.json').files.sha256)

$signer = New-Object Security.Cryptography.ECDsaCng(
  [Security.Cryptography.CngKey]::Import([Convert]::FromBase64String($env:UPDATE_KEY.Trim()), [Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob))
$latest = Join-Path ([IO.Path]::GetTempPath()) "vox-$Version"
if (Test-Path $latest) { Remove-Item -Recurse -Force $latest }
New-Item -ItemType Directory -Force $latest | Out-Null

function Write-Manifest([string] $Name, [string] $Field, [string] $File) {
  $sha = (Get-FileHash -Algorithm SHA256 $File).Hash.ToLowerInvariant()
  $manifest = [ordered]@{ version = $Version; $Field = [ordered]@{ url = "$filesUrl/$sha"; size = (Get-Item $File).Length; sha256 = $sha } }
  $bytes = $utf8.GetBytes(($manifest | ConvertTo-Json -Depth 4 -Compress))
  [IO.File]::WriteAllBytes((Join-Path $latest "$Name.json"), $bytes)
  [IO.File]::WriteAllBytes((Join-Path $latest "$Name.sig"), $signer.SignData($bytes, [Security.Cryptography.HashAlgorithmName]::SHA256))
  $sha
}

$sha = Write-Manifest 'update' 'installer' $Setup
$macSha = Write-Manifest 'mac' 'archive' $MacZip
"Vox $Version：Windows 安裝檔 $([math]::Round((Get-Item $Setup).Length / 1MB, 1)) MB，Mac 版 $([math]::Round((Get-Item $Dmg).Length / 1MB, 1)) MB"

Send-R2 $Setup "files/$sha" 'public, max-age=31536000, immutable'
Send-R2 $MacZip "files/$macSha" 'public, max-age=31536000, immutable'
Send-R2 $Setup 'latest/VoxSetup.exe' 'no-cache'
Send-R2 $Dmg 'latest/Vox.dmg' 'no-cache'
foreach ($name in @('update.sig', 'update.json', 'mac.sig', 'mac.json')) { Send-R2 (Join-Path $latest $name) "latest/$name" 'no-cache' }

gh release create "v$Version" --repo $env:GITHUB_REPOSITORY --target $env:GITHUB_SHA --title "Vox $Version" --generate-notes $Setup $Dmg

$keep = @(@($sha, $macSha, $modelHash) + $previousBlobs + $legacyBlobs | ForEach-Object { "files/$_" })
$objects = @((aws s3api list-objects-v2 --bucket $bucket --prefix files/ --output json | Out-String | ConvertFrom-Json).Contents)
$missing = @($keep | Where-Object { $objects.Key -notcontains $_ })
if ($missing.Count) { throw "桶裡少了要保留的檔，先不清：$($missing -join '、')" }
$cutoff = [DateTime]::UtcNow.AddHours(-48)
$stale = @($objects | Where-Object { $keep -notcontains $_.Key -and ([DateTimeOffset]$_.LastModified).UtcDateTime -lt $cutoff })
foreach ($object in $stale) { aws s3 rm "s3://$bucket/$($object.Key)" }
"清掉 $($stale.Count) 個舊檔，$([math]::Round(($stale | Measure-Object Size -Sum).Sum / 1MB)) MB"

foreach ($url in @("$filesUrl/$sha", "$filesUrl/$macSha", "$filesUrl/$modelHash", "$updateUrl/update.json", "$updateUrl/mac.json")) {
  $request = [Net.HttpWebRequest]::Create($url)
  $request.AddRange(0, 0)
  $response = $request.GetResponse()
  $status = [int]$response.StatusCode
  $response.Close()
  if ($status -ne 206) { throw "發完之後 $url 回 $status" }
}
