param(
  [Parameter(Mandatory)] [string] $Key,
  [string] $UpdateUrl,
  [string] $Bucket
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build-release'
$utf8 = New-Object Text.UTF8Encoding $false
if ($Bucket -and (git -C $root status --porcelain)) { throw '有還沒提交的修改' }
if ($Bucket) {
  . (Join-Path $PSScriptRoot 'r2.ps1')
  $previousBlobs = @(
    (Read-R2Text $Bucket 'latest/update.json' | ConvertFrom-Json).installer.sha256,
    (Read-R2Text $Bucket 'latest/mac.json' | ConvertFrom-Json).archive.sha256
  )
}

if (-not $UpdateUrl) {
  if ((Get-Content (Join-Path $root 'CMakeLists.txt') -Raw) -notmatch 'set\(VOX_UPDATE_URL "([^"]+)"') { throw 'CMakeLists.txt 裡找不到 VOX_UPDATE_URL' }
  $UpdateUrl = $Matches[1]
}
if ($UpdateUrl -notmatch '/latest$') { throw "UpdateUrl 要以 /latest 結尾：$UpdateUrl" }
$filesUrl = $UpdateUrl -replace '/latest$', '/files'

$version = (Get-Date).ToString('yyyy.MM.dd', [Globalization.CultureInfo]::InvariantCulture)
$taken = @(git -C $root tag -l "v$version" "v$version.*" | ForEach-Object { if ($_ -match '^v[0-9]+\.[0-9]+\.[0-9]+\.([0-9]+)$') { [int]$Matches[1] } else { 0 } })
if ($taken.Count) { $version = "$version.$(1 + ($taken | Measure-Object -Maximum).Maximum)" }

$out = Join-Path $build "release\v$version"
$upload = Join-Path $out 'upload'
$latest = Join-Path $upload 'latest'
$blobs = Join-Path $upload 'files'
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $latest, $blobs | Out-Null
$setup = Join-Path $latest 'VoxSetup.exe'
& (Join-Path $PSScriptRoot 'package.ps1') -Version $version -UpdateUrl $UpdateUrl -Setup $setup -Work $out

$sha = (Get-FileHash -Algorithm SHA256 $setup).Hash.ToLowerInvariant()
$size = (Get-Item $setup).Length
Copy-Item $setup (Join-Path $blobs $sha)
$manifest = [ordered]@{ version = $version; installer = [ordered]@{ url = "$filesUrl/$sha"; size = $size; sha256 = $sha } } | ConvertTo-Json -Depth 4 -Compress
$manifestBytes = $utf8.GetBytes($manifest)
[IO.File]::WriteAllBytes((Join-Path $latest 'update.json'), $manifestBytes)

$private = [Convert]::FromBase64String((Get-Content $Key -Raw).Trim())
$signer = New-Object Security.Cryptography.ECDsaCng([Security.Cryptography.CngKey]::Import($private, [Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob))
$signer.HashAlgorithm = [Security.Cryptography.CngAlgorithm]::Sha256
[IO.File]::WriteAllBytes((Join-Path $latest 'update.sig'), $signer.SignData($manifestBytes))

if ((git -C $root remote get-url origin) -notmatch 'github\.com[:/](.+?)(\.git)?$') { throw 'origin 不是 GitHub 的 repo' }
$repo = $Matches[1]
$ask = Join-Path $out 'credential.txt'
[IO.File]::WriteAllText($ask, "protocol=https`nhost=github.com`n`n", $utf8)
$token = (cmd /c "git credential fill < `"$ask`"" | Where-Object { $_ -like 'password=*' }) -replace '^password=', ''
Remove-Item $ask
if (-not $token) { throw '拿不到 GitHub 的登入憑證' }
$headers = @{ Authorization = "Bearer $token"; Accept = 'application/vnd.github+json' }
$ProgressPreference = 'SilentlyContinue'

$branch = (git -C $root rev-parse --abbrev-ref HEAD).Trim()
$head = (git -C $root rev-parse HEAD).Trim()
git -C $root fetch -q origin $branch
if ($LASTEXITCODE -ne 0 -or (git -C $root rev-parse "origin/$branch").Trim() -ne $head) { throw "先把 $branch 推上 GitHub，Mac 版在 GitHub 上建置" }
$dispatched = [DateTime]::UtcNow.AddSeconds(-5)
Invoke-RestMethod -Method Post -Uri "https://api.github.com/repos/$repo/actions/workflows/mac.yml/dispatches" -Headers $headers `
  -ContentType 'application/json' -Body (ConvertTo-Json @{ ref = $branch; inputs = @{ version = $version } }) | Out-Null
"等 GitHub 建置 Mac 版"
$run = $null
while (-not $run -or $run.status -ne 'completed') {
  Start-Sleep 20
  $runs = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/actions/workflows/mac.yml/runs?event=workflow_dispatch&head_sha=$head" -Headers $headers
  $run = $runs.workflow_runs | Where-Object { [DateTime]::Parse($_.created_at).ToUniversalTime() -ge $dispatched } | Select-Object -First 1
}
if ($run.conclusion -ne 'success') { throw "Mac 版建置失敗：$($run.html_url)" }
$artifact = (Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/actions/runs/$($run.id)/artifacts" -Headers $headers).artifacts |
  Where-Object { $_.name -eq 'vox-mac' }
if (-not $artifact) { throw 'Mac 版建置結果裡沒有 vox-mac' }
$macDir = Join-Path $out 'mac'
$macArchive = Join-Path $out 'vox-mac.zip'
Invoke-WebRequest -Uri $artifact.archive_download_url -Headers $headers -OutFile $macArchive
Expand-Archive $macArchive -DestinationPath $macDir
Remove-Item $macArchive
$macZip = Join-Path $macDir 'dist\Vox.zip'
$dmg = Join-Path $macDir 'dist\Vox.dmg'
foreach ($file in @($macZip, $dmg)) { if (-not (Test-Path $file)) { throw "Mac 版建置結果裡少了 $file" } }
Copy-Item $dmg (Join-Path $latest 'Vox.dmg')

$macSha = (Get-FileHash -Algorithm SHA256 $macZip).Hash.ToLowerInvariant()
$macSize = (Get-Item $macZip).Length
Copy-Item $macZip (Join-Path $blobs $macSha)
$macManifest = [ordered]@{ version = $version; archive = [ordered]@{ url = "$filesUrl/$macSha"; size = $macSize; sha256 = $macSha } } | ConvertTo-Json -Depth 4 -Compress
$macManifestBytes = $utf8.GetBytes($macManifest)
[IO.File]::WriteAllBytes((Join-Path $latest 'mac.json'), $macManifestBytes)
[IO.File]::WriteAllBytes((Join-Path $latest 'mac.sig'), $signer.SignData($macManifestBytes))

"Vox $version：Windows 安裝檔 $([math]::Round($size / 1MB, 1)) MB，Mac 版 $([math]::Round((Get-Item $dmg).Length / 1MB, 1)) MB"
"上傳資料夾：$upload"

if ($Bucket) {
  foreach ($blob in @($sha, $macSha)) {
    npx --yes wrangler r2 object put "$Bucket/files/$blob" --file (Join-Path $blobs $blob) --cache-control 'public, max-age=31536000, immutable' --remote
    if ($LASTEXITCODE -ne 0) { throw "上傳 files/$blob 失敗" }
  }
  foreach ($name in @('VoxSetup.exe', 'Vox.dmg', 'update.sig', 'update.json', 'mac.sig', 'mac.json')) {
    npx --yes wrangler r2 object put "$Bucket/latest/$name" --file (Join-Path $latest $name) --cache-control 'no-cache' --remote
    if ($LASTEXITCODE -ne 0) { throw "上傳 latest/$name 失敗" }
  }

  git -C $root tag "v$version"
  if ($LASTEXITCODE -ne 0) { throw "建立標籤 v$version 失敗" }
  git -C $root push -q origin "v$version"
  if ($LASTEXITCODE -ne 0) { throw "推送標籤 v$version 失敗" }
  $release = Invoke-RestMethod -Method Post -Uri "https://api.github.com/repos/$repo/releases" -Headers $headers -ContentType 'application/json' `
    -Body (ConvertTo-Json @{ tag_name = "v$version"; name = "Vox $version"; generate_release_notes = $true })
  foreach ($asset in @($setup, $dmg)) {
    Invoke-RestMethod -Method Post -Uri "https://uploads.github.com/repos/$repo/releases/$($release.id)/assets?name=$(Split-Path -Leaf $asset)" `
      -Headers $headers -ContentType 'application/octet-stream' -InFile $asset | Out-Null
  }
  "GitHub Release：$($release.html_url)"

  if ((Get-Content (Join-Path $PSScriptRoot 'deps.ps1') -Raw) -notmatch "\`$modelHash\s*=\s*'([0-9a-f]{64})'") { throw 'deps.ps1 裡找不到模型檔的 sha256' }
  $modelHash = $Matches[1]
  $legacyBlobs = @((Read-R2Text $Bucket 'latest/manifest.json' | ConvertFrom-Json).files.sha256)
  $keep = @(@($sha, $macSha, $modelHash) + $previousBlobs + $legacyBlobs | ForEach-Object { "files/$_" })
  $objects = Get-R2Objects $Bucket
  $missing = @($keep | Where-Object { $objects.Key -notcontains $_ })
  if ($missing.Count) { throw "桶裡少了要保留的檔，先不清：$($missing -join '、')" }
  $cutoff = [DateTime]::UtcNow.AddHours(-48)
  $stale = @($objects | Where-Object { $_.Key -like 'files/*' -and $keep -notcontains $_.Key -and $_.LastModified -lt $cutoff })
  foreach ($object in $stale) { Remove-R2Object $Bucket $object.Key }
  "清掉 $($stale.Count) 個舊檔，$([math]::Round(($stale | Measure-Object Size -Sum).Sum / 1MB)) MB"
  foreach ($url in @("$filesUrl/$sha", "$filesUrl/$macSha", "$filesUrl/$modelHash", "$UpdateUrl/update.json")) {
    $request = [Net.HttpWebRequest]::Create($url)
    $request.AddRange(0, 0)
    $response = $request.GetResponse()
    $status = [int]$response.StatusCode
    $response.Close()
    if ($status -ne 206) { throw "清完之後 $url 回 $status" }
  }
}
