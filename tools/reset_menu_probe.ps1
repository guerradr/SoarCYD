$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$p.Write("S 240 231`n"); Start-Sleep -Milliseconds 700   # SETUP
$p.Write("X`n"); Start-Sleep -Milliseconds 300
$p.Write("S 150 199`n"); Start-Sleep -Milliseconds 700   # RESET row (7)
$p.Write("X`n"); Start-Sleep -Milliseconds 300
$p.Write("S 150 221`n"); Start-Sleep -Milliseconds 700   # RESUME row (8)
$p.Write("X`n"); Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 4) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 150 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]|\[touch\]' } | Select-Object -Last 5
