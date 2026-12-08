# Builds the PC render check with Zig and turns the frame into a PNG.
# Usage: tools\build_native.ps1 [-Frame 0.8]
param([float]$Frame = 0.8)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$zig = 'C:\tools\zig-x86_64-windows-0.17.1\zig.exe'
if (-not (Test-Path $zig)) { throw "zig not found at $zig" }
Push-Location $root
try {
    & $zig c++ -std=c++17 -O2 -I src pc/native_main.cpp src/render/renderer.cpp src/render/glider_view.cpp src/sim/flight.cpp src/terrain.cpp -o pc/render_test.exe
    if ($LASTEXITCODE -ne 0) { throw "zig build failed" }
    & ./pc/render_test.exe pc/frame.ppm $Frame
    if ($LASTEXITCODE -ne 0) { throw "render failed" }
    python -c "from PIL import Image; im=Image.open('pc/frame.ppm'); im.save('pc/frame.png')"
    if ($LASTEXITCODE -ne 0) { throw "ppm2png failed" }
    Write-Host "OK: pc/frame.png" -ForegroundColor Green
}
finally {
    Pop-Location
}
