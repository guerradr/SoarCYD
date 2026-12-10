$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$p.Write("M"); Start-Sleep -Milliseconds 600            # open the settings drawer
$p.Write("S 150 180`n"); Start-Sleep -Milliseconds 800  # RADIO row (7)
$p.Write("X`n"); Start-Sleep -Milliseconds 200
$p.Write("S 150 60`n"); Start-Sleep -Milliseconds 400   # select row 1 (ELE) on the page
$p.Write("X`n"); Start-Sleep -Milliseconds 200
$p.Write("S 162 200`n"); Start-Sleep -Milliseconds 400  # CH+ button
$p.Write("X`n"); Start-Sleep -Milliseconds 200
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 2) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 120 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]|\[radio\]|\[touch\]' }
