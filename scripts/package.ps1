param(
  [Parameter(Mandatory)] [string] $Version,
  [Parameter(Mandatory)] [string] $UpdateUrl,
  [Parameter(Mandatory)] [string] $Setup,
  [Parameter(Mandatory)] [string] $Work
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build-release'
$makensis = Join-Path $root 'deps\nsis\makensis.exe'
$utf8 = New-Object Text.UTF8Encoding $false
if (-not (Test-Path $makensis)) { throw "少了 $makensis，先跑 scripts\deps.ps1" }
$parts = @($Version.Split('.'))
$versionNumbers = (@($parts) + @('0') * (4 - $parts.Count)) -join '.'

cmake -S $root -B $build -DVOX_DEVTOOLS=OFF "-DVOX_UPDATE_URL=$UpdateUrl" "-DVOX_VERSION=$Version"
if ($LASTEXITCODE -ne 0) { throw '設定建置失敗' }
cmake --build $build --config Release --target vox vox-separate vox-launcher
if ($LASTEXITCODE -ne 0) { throw '建置失敗' }

$built = Join-Path $build 'Release'
$payload = Join-Path $Work 'payload'
if (Test-Path $payload) { Remove-Item -Recurse -Force $payload }
New-Item -ItemType Directory -Force $payload | Out-Null
foreach ($name in @('Vox.exe', 'vox-separate.exe', 'onnxruntime.dll', 'LICENSE.txt', 'THIRD_PARTY_NOTICES.txt', 'ui', 'models')) {
  $source = Join-Path $built $name
  if (-not (Test-Path $source)) { throw "建置結果裡少了 $name" }
  Copy-Item -Recurse $source $payload
}
$launcher = Join-Path $built 'vox-launcher.exe'
if (-not (Test-Path $launcher)) { throw '建置結果裡少了 vox-launcher.exe' }

$checks = @('!macro findMissingFiles DIR', '  StrCpy $1 ""')
foreach ($file in Get-ChildItem -Recurse -File $payload) {
  $relative = $file.FullName.Substring($payload.Length + 1)
  if ($relative -match '[$"]') { throw "檔名有安裝程式寫不進去的字元：$relative" }
  $checks += "  IfFileExists `"`${DIR}\$relative`" +2"
  $checks += "  StrCpy `$1 `"$relative`""
}
$checks += '!macroend'
$filesNsh = Join-Path $Work 'files.nsh'
[IO.File]::WriteAllText($filesNsh, ($checks -join "`r`n") + "`r`n", $utf8)

& $makensis /V2 "/DVERSION=$Version" "/DVERSION_NUMBERS=$versionNumbers" "/DPAYLOAD=$payload" "/DLAUNCHER=$launcher" "/DOUTPUT=$Setup" `
  "/DICON=$(Join-Path $root 'res\vox.ico')" "/DFILES_NSH=$filesNsh" (Join-Path $root 'scripts\installer.nsi')
if ($LASTEXITCODE -ne 0) { throw '安裝檔打包失敗' }
