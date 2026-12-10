$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$p.Write("A"); Start-Sleep -Milliseconds 700           # open the radio page
$p.Write("S 150 60`n"); Start-Sleep -Milliseconds 500   # select row 1 (ELE)
$p.Write("S 162 205`n"); Start-Sleep -Milliseconds 500  # CH+ button
$p.Write("S 221 205`n"); Start-Sleep -Milliseconds 500  # INV button
$p.Write("S 280 205`n"); Start-Sleep -Milliseconds 500  # TRIM button
$p.Write("S 101 205`n"); Start-Sleep -Milliseconds 500  # CH- button
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 3) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 120 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[radio\]' }
