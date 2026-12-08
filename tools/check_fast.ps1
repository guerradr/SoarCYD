# Fast check: the firmware builds for the CYD.
# Usage: tools\check_fast.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    pio run -e cyd2usb
    if ($LASTEXITCODE -ne 0) { throw "CYD build failed (exit $LASTEXITCODE)" }
    Write-Host "OK: CYD firmware builds" -ForegroundColor Green
}
finally {
    Pop-Location
}
