$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
$p.Write("S 240 231`n"); Start-Sleep -Milliseconds 800   # open SETUP
$p.Write("X`n"); Start-Sleep -Milliseconds 300
$p.Write("S 150 180`n"); Start-Sleep -Milliseconds 800   # TX ELEV row (7)
$p.Write("X`n"); Start-Sleep -Milliseconds 300
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 3) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 150 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[menu\]|\[touch\]' }
