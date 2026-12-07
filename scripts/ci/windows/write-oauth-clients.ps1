# Write opensb-oauth-clients.json next to boot (CWD / win next to starbound.exe).
# ASCII-only. Never logs clientId values. Public Client ID only (PKCE Desktop) — no client secret.
#
# Env:
#   OPENSB_OAUTH_GOOGLE_CLIENT_ID   (required for Google Drive Link UX)
#   OPENSB_OAUTH_ONEDRIVE_CLIENT_ID (optional)
#   OPENSB_OAUTH_ONEDRIVE_TENANT    (optional; default consumers)
#
# Usage:
#   pwsh -File scripts/ci/windows/write-oauth-clients.ps1 -OutDirs dist,client_distribution/win,windows/win

param(
  [Parameter(Mandatory = $true)]
  [string[]]$OutDirs
)

$ErrorActionPreference = "Stop"
$utf8NoBom = New-Object System.Text.UTF8Encoding $false

$googleId = $env:OPENSB_OAUTH_GOOGLE_CLIENT_ID
$msId = $env:OPENSB_OAUTH_ONEDRIVE_CLIENT_ID
$msTenant = $env:OPENSB_OAUTH_ONEDRIVE_TENANT
if ([string]::IsNullOrWhiteSpace($msTenant)) { $msTenant = "consumers" }

$hasGoogle = -not [string]::IsNullOrWhiteSpace($googleId)
$hasMs = -not [string]::IsNullOrWhiteSpace($msId)

if (-not $hasGoogle -and -not $hasMs) {
  Write-Host "::warning::OPENSB_OAUTH_*_CLIENT_ID unset — skip opensb-oauth-clients.json (Browse-only Sync Cloud)"
  exit 0
}

$obj = [ordered]@{}
if ($hasGoogle) {
  $obj["googleDrive"] = [ordered]@{ clientId = $googleId.Trim() }
}
if ($hasMs) {
  $obj["oneDrive"] = [ordered]@{ clientId = $msId.Trim(); tenant = $msTenant.Trim() }
}

$json = ($obj | ConvertTo-Json -Depth 4) + "`n"

foreach ($dir in $OutDirs) {
  if (-not $dir) { continue }
  if (-not (Test-Path -LiteralPath $dir)) {
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
  }
  $outPath = Join-Path $dir "opensb-oauth-clients.json"
  [System.IO.File]::WriteAllText($outPath, $json, $utf8NoBom)
  Write-Host ("wrote {0} (clientId values not logged)" -f $outPath)
}

exit 0
