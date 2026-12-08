$ErrorActionPreference = 'Stop'
$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false
$p.RtsEnable = $false
$p.ReadTimeout = 3000
$p.Open()
Start-Sleep -Milliseconds 1200
$p.DiscardInBuffer()
function Send($s) { $p.Write($s); Start-Sleep -Milliseconds 900 }
function Drain {
  $all = ''
  while ($true) {
    try { $c = $p.ReadExisting(); if ([string]::IsNullOrEmpty($c)) { break } ; $all += $c } catch { break }
    Start-Sleep -Milliseconds 120
  }
  return $all
}
Start-Sleep -Seconds 1
$boot = Drain
"=== boot ==="
$boot -split "`r?`n" | Where-Object { $_ -match 'sim|wind|PicaSim|heap' } | Select-Object -First 6
Send 'M'
Start-Sleep -Milliseconds 700
"=== menu open fps ==="
(Drain) -split "`r?`n" | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 3
Send 'M'
Send 'P'
Start-Sleep -Milliseconds 600
"=== plane next ==="
(Drain) -split "`r?`n" | Where-Object { $_ -match 'menu|\[sim\]' } | Select-Object -Last 3
Send '2'
Start-Sleep -Milliseconds 900
"=== alpine ==="
(Drain) -split "`r?`n" | Where-Object { $_ -match 'menu|wind|\[sim\]' } | Select-Object -Last 4
Send '3'
Start-Sleep -Milliseconds 900
"=== coast ==="
(Drain) -split "`r?`n" | Where-Object { $_ -match 'menu|wind|\[sim\]' } | Select-Object -Last 4
Send '1'
Start-Sleep -Milliseconds 500
$p.Close()
