$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$p.Write("V")   # chase -> pilot
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 6) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 150 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]' } | Select-Object -Last 1
