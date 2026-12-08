$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open()
Start-Sleep -Milliseconds 300
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
$tick = 0
while ($sw.Elapsed.TotalSeconds -lt 180) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  $tick++
  if ($tick % 40 -eq 0) { $p.Write('D') }
  if ($tick % 120 -eq 60) { $p.Write('M') }
  Start-Sleep -Milliseconds 250
}
$p.Close()
$t = $sb.ToString()
"bytes: $($t.Length)"
"--- reset/panic markers ---"
($t -split "`r?`n") | Where-Object { $_ -match 'rst:0x|Guru Meditation|abort\(\)|assert|Backtrace|panic|WDT|PicaSim CYD' } | Select-Object -First 15
"--- sim lines total ---"
$sim = ($t -split "`r?`n") | Where-Object { $_ -match '\[sim\]' }
"count: $($sim.Count)"
$sim | Select-Object -Last 2
