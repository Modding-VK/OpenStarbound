# H5 Windows contract probe - pure model suites (58 tests with VAL-STR bridge).
# Does not enable STAR_ENABLE_WORLDGEN_GL_COMPUTE or claim GPU compute.
param(
  [Parameter(Mandatory = $false)]
  [string]$ExePath = ".\dist\world_generation_contract_tests.exe",

  [Parameter(Mandatory = $false)]
  [string]$LogPath = ".\h5-contract-probe-run.txt"
)

$ErrorActionPreference = "Stop"

$filter = @(
  "WorldGenerationHardwareSelectionTest.*",
  "WorldGenerationDeliveryMetricsTest.*",
  "WorldGenerationExecutionProfileTest.*",
  "WorldGenerationScenarioMatrixTest.*",
  "WorldGenerationScenarioCampaignTest.*",
  "WorldGenerationScaleEvidenceTest.*",
  "WorldGenerationWorldThreadScaleTest.*",
  "WorldGenerationAdoptionGatesTest.*",
  "WorldGenerationH5M50ContractsTest.*",
  "WorldGenerationH5M75ContractsTest.*",
  "WorldGenerationH5M100ContractsTest.*",
  "WorldGenerationH5Mod02ContentM25Test.*",
  "WorldGenerationH5ValStrBridgeM25Test.*",
  "WorldGenerationH5ValLiveBridgeM25Test.*",
  "WorldGenerationH5Td01L5TracyZonesCiteM25Test.*",
  "WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test.*",
  "WorldGenerationH5Td03LinuxTracyDiagCiM25Test.*",
  "WorldGenerationEquivalenceVersionTest.*",
  "WorldGenerationPlatformMatrixTest.*",
  "WorldGenerationResourceGovernorTest.*",
  "WorldGenerationScaleMetricsTest.*"
) -join ":"

if (-not (Test-Path -LiteralPath $ExePath)) {
  Write-Error "Missing $ExePath - build target world_generation_contract_tests first."
}

Write-Host "H5 contract probe"
Write-Host "exe=$ExePath"
Write-Host "filter=$filter"

& $ExePath --gtest_filter=$filter 2>&1 | Tee-Object -FilePath $LogPath
$code = $LASTEXITCODE
Write-Host "exit=$code log=$LogPath"
exit $code
