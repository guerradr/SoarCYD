$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open()
Start-Sleep -Milliseconds 300
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
$n = 0
while ($sw.Elapsed.TotalSeconds -lt 150) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  $n++
  if ($n % 60 -eq 0) { $p.Write('R') }
  if ($n % 90 -eq 0) { $p.Write('M') }
  if ($n % 90 -eq 45) { $p.Write('P') }
  Start-Sleep -Milliseconds 250
}
$p.Close()
$t = $sb.ToString()
"chars: $($t.Length)"
($t -split "`r?`n") | Where-Object { $_ -match 'Guru|abort|assert|rst:|Backtrace|panic|WDT|last reset|boot:' } | Select-Object -First 12
"last lines:"
($t -split "`r?`n") | Where-Object { $_ -match '\[sim\]|\[menu\]' } | Select-Object -Last 3
