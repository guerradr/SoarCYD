$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 30) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 200
}
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[thermal\]|\[score\]|\[wind\]' } | Select-Object -First 8
"--- sim ---"
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 3
