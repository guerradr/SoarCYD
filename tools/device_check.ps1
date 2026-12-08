# Device evidence in one command: dump a frame for each scenery and verify the
# drawn content numerically (sun/glow/ground gradient, wind vane, snow).
# Needs the CYD on COM5. Each dump takes ~13 s (153 KB at 115200).
#   powershell -ExecutionPolicy Bypass -File tools/device_check.ps1
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$frames = @(
    @{ name = "MEADOW"; pre = "1"; file = "pc/device_meadow.png" },
    @{ name = "ALPINE"; pre = "2"; file = "pc/device_alpine.png" },
    @{ name = "COAST";  pre = "3"; file = "pc/device_coast.png" }
)

$fail = 0
foreach ($f in $frames) {
    Write-Host "--- $($f.name) ---"
    python tools/frame_dump.py COM5 $f.file 4 $f.pre
    if ($LASTEXITCODE -ne 0) { Write-Host "FAIL: dump for $($f.name)"; $fail++; continue }
    python tools/frame_verify.py $f.file
    if ($LASTEXITCODE -ne 0) { $fail++ }
    python tools/vane_verify.py $f.file
    if ($LASTEXITCODE -ne 0) { $fail++ }
    python tools/pip_verify.py $f.file
    if ($LASTEXITCODE -ne 0) { $fail++ }
}

if ($fail -ne 0) { Write-Host "FAIL: $fail device check(s)"; exit 1 }
Write-Host "OK: device frames verified"
exit 0
