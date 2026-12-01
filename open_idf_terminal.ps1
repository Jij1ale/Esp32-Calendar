[CmdletBinding()]
param([string]$IdfPath = $env:IDF_PATH)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($IdfPath)) {
    throw 'Use an ESP-IDF 5.4 terminal, or pass -IdfPath pointing to your ESP-IDF 5.4 installation.'
}
$exportScript = Join-Path $IdfPath 'export.ps1'
if (-not (Test-Path -LiteralPath $exportScript -PathType Leaf)) {
    throw "ESP-IDF export.ps1 not found: $exportScript"
}
. $exportScript
Set-Location -LiteralPath $PSScriptRoot
Write-Host 'Project environment loaded. Run: idf.py set-target esp32s3; idf.py build'
