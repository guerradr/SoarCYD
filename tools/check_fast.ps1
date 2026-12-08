# Fast check: the firmware builds for the CYD, and the rasteriser passes its
# large-triangle unit tests (banded == full frame).
# Usage: tools\check_fast.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    pio run -e cyd2usb
    if ($LASTEXITCODE -ne 0) { throw "CYD build failed (exit $LASTEXITCODE)" }
    Write-Host "OK: CYD firmware builds" -ForegroundColor Green
    & (Join-Path $PSScriptRoot 'raster_check.ps1')
    if ($LASTEXITCODE -ne 0) { throw "raster check failed" }
}
finally {
    Pop-Location
}
