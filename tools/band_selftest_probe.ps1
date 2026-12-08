$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$t0 = [Diagnostics.Stopwatch]::StartNew()
while ($t0.Elapsed.TotalSeconds -lt 14) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 200
}
# hold the bars on the panel for a few seconds so they can be looked at
$p.Write("Y")
Start-Sleep -Seconds 4
$t1 = [Diagnostics.Stopwatch]::StartNew()
while ($t1.Elapsed.TotalSeconds -lt 6) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 200
}
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[disp\]|\[boot\]|\[sim\]' } | Select-Object -Last 5
