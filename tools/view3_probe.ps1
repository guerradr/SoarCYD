$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
$p.Write("V"); Start-Sleep -Milliseconds 600      # Chase+PIP -> Chase
$p.Write("V"); Start-Sleep -Milliseconds 600      # Chase -> Pilot
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 8) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 150
}
$p.Write("V"); Start-Sleep -Milliseconds 900      # Pilot -> Chase+PIP
$sw.Restart()
while ($sw.Elapsed.TotalSeconds -lt 6) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 150
}
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]|\[thermal\]' } | Select-Object -First 8
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 2
