$r2CredentialFile = Join-Path $env:USERPROFILE '.vox\r2.json'

function Get-Sha256Hex([byte[]] $bytes) {
  $sha = [Security.Cryptography.SHA256]::Create()
  ($sha.ComputeHash($bytes) | ForEach-Object { $_.ToString('x2') }) -join ''
}

function Get-HmacSha256([byte[]] $key, [string] $text) {
  (New-Object Security.Cryptography.HMACSHA256 (, $key)).ComputeHash([Text.Encoding]::UTF8.GetBytes($text))
}

function Invoke-R2Request {
  param([string] $Method, [string] $Bucket, [string] $Key = '', [hashtable] $Query = @{})
  if (-not (Test-Path $r2CredentialFile)) { throw "少了 $r2CredentialFile" }
  $credential = Get-Content $r2CredentialFile -Raw | ConvertFrom-Json
  foreach ($field in @('accessKeyId', 'secretAccessKey', 'endpoint')) { if (-not $credential.$field) { throw "$r2CredentialFile 少了 $field" } }
  $endpoint = [Uri]$credential.endpoint
  $path = '/' + ((@($Bucket) + @($Key.Split('/') | Where-Object { $_ }) | ForEach-Object { [Uri]::EscapeDataString($_) }) -join '/')
  $queryText = (@($Query.Keys | Sort-Object -CaseSensitive) | ForEach-Object { "$([Uri]::EscapeDataString($_))=$([Uri]::EscapeDataString([string]$Query[$_]))" }) -join '&'
  $now = [DateTime]::UtcNow
  $stamp = $now.ToString('yyyyMMddTHHmmssZ', [Globalization.CultureInfo]::InvariantCulture)
  $day = $now.ToString('yyyyMMdd', [Globalization.CultureInfo]::InvariantCulture)
  $payload = Get-Sha256Hex ([byte[]]@())
  $signedHeaders = 'host;x-amz-content-sha256;x-amz-date'
  $canonical = "$Method`n$path`n$queryText`nhost:$($endpoint.Authority)`nx-amz-content-sha256:$payload`nx-amz-date:$stamp`n`n$signedHeaders`n$payload"
  $scope = "$day/auto/s3/aws4_request"
  $toSign = "AWS4-HMAC-SHA256`n$stamp`n$scope`n$(Get-Sha256Hex ([Text.Encoding]::UTF8.GetBytes($canonical)))"
  $signingKey = [Text.Encoding]::UTF8.GetBytes("AWS4$($credential.secretAccessKey)")
  foreach ($part in @($day, 'auto', 's3', 'aws4_request')) { $signingKey = Get-HmacSha256 $signingKey $part }
  $signature = ((Get-HmacSha256 $signingKey $toSign) | ForEach-Object { $_.ToString('x2') }) -join ''
  $headers = @{
    'x-amz-content-sha256' = $payload
    'x-amz-date' = $stamp
    Authorization = "AWS4-HMAC-SHA256 Credential=$($credential.accessKeyId)/$scope, SignedHeaders=$signedHeaders, Signature=$signature"
  }
  $uri = "$($endpoint.Scheme)://$($endpoint.Authority)$path$(if ($queryText) { "?$queryText" })"
  Invoke-WebRequest -UseBasicParsing -Method $Method -Uri $uri -Headers $headers
}

function Get-R2Objects([string] $Bucket) {
  $objects = @()
  $token = $null
  do {
    $query = @{ 'list-type' = '2' }
    if ($token) { $query['continuation-token'] = $token }
    $page = [xml](Invoke-R2Request -Method GET -Bucket $Bucket -Query $query).Content
    $objects += @($page.ListBucketResult.Contents | Where-Object { $_ } | ForEach-Object {
      [pscustomobject]@{ Key = $_.Key; Size = [long]$_.Size; LastModified = [DateTime]::Parse($_.LastModified).ToUniversalTime() }
    })
    $token = if ($page.ListBucketResult.IsTruncated -eq 'true') { $page.ListBucketResult.NextContinuationToken } else { $null }
  } while ($token)
  $objects
}

function Read-R2Text([string] $Bucket, [string] $Key) {
  $response = Invoke-R2Request -Method GET -Bucket $Bucket -Key $Key
  [Text.Encoding]::UTF8.GetString($response.RawContentStream.ToArray())
}

function Remove-R2Object([string] $Bucket, [string] $Key) {
  $response = Invoke-R2Request -Method DELETE -Bucket $Bucket -Key $Key
  if ($response.StatusCode -ne 204) { throw "刪 $Key 回 $($response.StatusCode)" }
}
