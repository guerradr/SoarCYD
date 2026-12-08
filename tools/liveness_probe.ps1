$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$p.Write("1`n")
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 18) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 200
}
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]|\[wind\]' } | Select-Object -Last 2
"--- last sim lines (liveness) ---"
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 3
