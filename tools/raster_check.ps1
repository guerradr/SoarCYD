# Rasteriser check: runs the large-triangle unit tests and compares rendering
# with 15 bands (the firmware layout) against one 240-row band.
# Usage: tools\raster_check.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$zig = 'C:\tools\zig-x86_64-windows-0.17.1\zig.exe'
if (-not (Test-Path $zig)) { throw "zig not found at $zig" }
Push-Location $root
try {
    & $zig c++ -std=c++17 -O2 -I src pc/raster_test.cpp src/render/renderer.cpp -o pc/raster_test.exe
    if ($LASTEXITCODE -ne 0) { throw "zig build failed (bands)" }
    & $zig c++ -std=c++17 -O2 -DBAND_HEIGHT=240 -I src pc/raster_test.cpp src/render/renderer.cpp -o pc/raster_test_1band.exe
    if ($LASTEXITCODE -ne 0) { throw "zig build failed (1 band)" }

    New-Item -ItemType Directory -Force pc\band16, pc\band240 | Out-Null
    & ./pc/raster_test.exe pc\band16\final.ppm
    if ($LASTEXITCODE -ne 0) { throw "raster tests failed" }
    Move-Item pc\raster_case*.ppm pc\band16\ -Force
    & ./pc/raster_test_1band.exe pc\band240\final.ppm | Out-Null
    Move-Item pc\raster_case*.ppm pc\band240\ -Force

    python -c @"
from PIL import Image
ok = True
for k in range(6):
    a = Image.open(r'pc/band16/raster_case%d.ppm' % k)
    b = Image.open(r'pc/band240/raster_case%d.ppm' % k)
    if a.tobytes() != b.tobytes(): print('case %d differs' % k); ok = False
print('OK: bands identical to full frame' if ok else 'FAIL: band rendering differs')
raise SystemExit(0 if ok else 1)
"@
    if ($LASTEXITCODE -ne 0) { throw "band comparison failed" }
    Write-Host "OK: raster checks passed" -ForegroundColor Green
}
finally {
    Pop-Location
}
