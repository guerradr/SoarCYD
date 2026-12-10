$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
foreach ($k in @("E","P","P","1","V")) { $p.Write($k); Start-Sleep -Milliseconds 600 }
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 3) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 120 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]' } | Select-Object -Last 2
