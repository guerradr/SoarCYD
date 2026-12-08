# Captures serial output from the CYD for a few seconds.
# Usage: tools\serial_capture.ps1 [-Port COM5] [-Baud 115200] [-Seconds 8]
param(
    [string]$Port = 'COM5',
    [int]$Baud = 115200,
    [int]$Seconds = 8
)
$ErrorActionPreference = 'Stop'
$sp = New-Object System.IO.Ports.SerialPort($Port, $Baud, [System.IO.Ports.Parity]::None, 8, [System.IO.Ports.StopBits]::One)
$sp.ReadTimeout = 500
$sp.DtrEnable = $false
$sp.RtsEnable = $false
$sp.Open()
try {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) {
        try { Write-Output $sp.ReadLine() } catch [TimeoutException] { }
    }
}
finally {
    $sp.Close()
}
