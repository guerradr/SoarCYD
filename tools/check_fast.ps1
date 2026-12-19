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
    $zig = 'C:\tools\zig-x86_64-windows-0.17.1\zig.exe'
    & $zig c++ -std=c++17 -O2 -DBAND_HEIGHT=240 -I src pc/sun_test.cpp src/render/renderer.cpp src/terrain.cpp -o pc/sun_test.exe
    if ($LASTEXITCODE -ne 0) { throw "sun test build failed" }
    & ./pc/sun_test.exe
    if ($LASTEXITCODE -ne 0) { throw "sun/ground check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/fxaa_test.cpp -o pc/fxaa_test.exe
    if ($LASTEXITCODE -ne 0) { throw "FXAA test build failed" }
    & ./pc/fxaa_test.exe
    if ($LASTEXITCODE -ne 0) { throw "FXAA filter check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/cam_test.cpp src/render/renderer.cpp -o pc/cam_test.exe
    if ($LASTEXITCODE -ne 0) { throw "camera test build failed" }
    & ./pc/cam_test.exe
    if ($LASTEXITCODE -ne 0) { throw "chase camera check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/photo_test.cpp src/render/renderer.cpp src/terrain.cpp -o pc/photo_test.exe
    if ($LASTEXITCODE -ne 0) { throw "photo test build failed" }
    & ./pc/photo_test.exe
    if ($LASTEXITCODE -ne 0) { throw "photo projection/occlusion check failed" }
    python tools\photo_align.py
    if ($LASTEXITCODE -ne 0) { throw "photo alignment check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/physics_test.cpp src/content.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp -o pc/physics_test.exe
    if ($LASTEXITCODE -ne 0) { throw "physics test build failed" }
    & ./pc/physics_test.exe
    if ($LASTEXITCODE -ne 0) { throw "physics trajectory/step-policy check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/wind_test.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp -o pc/wind_test.exe
    if ($LASTEXITCODE -ne 0) { throw "wind test build failed" }
    & ./pc/wind_test.exe
    if ($LASTEXITCODE -ne 0) { throw "wind/launch check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/content_test.cpp src/content.cpp src/ui/menu.cpp src/sim/flight.cpp src/terrain.cpp src/render/glider_view.cpp src/render/renderer.cpp -o pc/content_test.exe
    if ($LASTEXITCODE -ne 0) { throw "content test build failed" }
    & ./pc/content_test.exe
    if ($LASTEXITCODE -ne 0) { throw "plane/scenery/menu check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/hud_test.cpp src/ui/hud.cpp src/ui/start_screen.cpp src/ui/menu.cpp src/content.cpp src/terrain.cpp src/render/renderer.cpp -o pc/hud_test.exe
    if ($LASTEXITCODE -ne 0) { throw "HUD/start screen test build failed" }
    & ./pc/hud_test.exe
    if ($LASTEXITCODE -ne 0) { throw "HUD/start screen check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/radio_test.cpp src/ui/radio_page.cpp src/render/renderer.cpp -o pc/radio_test.exe
    if ($LASTEXITCODE -ne 0) { throw "radio test build failed" }
    & ./pc/radio_test.exe
    if ($LASTEXITCODE -ne 0) { throw "radio setup check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/bind_test.cpp -o pc/bind_test.exe
    if ($LASTEXITCODE -ne 0) { throw "bind test build failed" }
    & ./pc/bind_test.exe
    if ($LASTEXITCODE -ne 0) { throw "DSM bind wizard check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/pip_test.cpp src/render/renderer.cpp src/render/glider_view.cpp src/sim/flight.cpp src/terrain.cpp src/content.cpp src/ui/radio_page.cpp -o pc/pip_test.exe
    if ($LASTEXITCODE -ne 0) { throw "attitude window test build failed" }
    & ./pc/pip_test.exe
    if ($LASTEXITCODE -ne 0) { throw "attitude window check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/soar_test.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp src/content.cpp -o pc/soar_test.exe
    if ($LASTEXITCODE -ne 0) { throw "soaring test build failed" }
    & ./pc/soar_test.exe
    if ($LASTEXITCODE -ne 0) { throw "thermal/score check failed" }
    & $zig c++ -std=c++17 -O2 -I src pc/quality_test.cpp src/sim/flight.cpp src/terrain.cpp src/render/renderer.cpp src/content.cpp -o pc/quality_test.exe
    if ($LASTEXITCODE -ne 0) { throw "flight quality test build failed" }
    & ./pc/quality_test.exe
    if ($LASTEXITCODE -ne 0) { throw "flight quality check failed" }
}
finally {
    Pop-Location
}
