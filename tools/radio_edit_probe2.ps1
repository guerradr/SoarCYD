$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$p.Write("A"); Start-Sleep -Milliseconds 600            # radio page
$p.Write("S 150 74`n"); Start-Sleep -Milliseconds 400    # row 1 = ELE
$p.Write("S 99 207`n"); Start-Sleep -Milliseconds 400    # CH+
$p.Write("S 158 207`n"); Start-Sleep -Milliseconds 400   # INV
$p.Write("S 217 207`n"); Start-Sleep -Milliseconds 400   # TRIM
$p.Write("S 99 207`n"); Start-Sleep -Milliseconds 400    # CH+
$p.Write("S 276 207`n"); Start-Sleep -Milliseconds 400   # BACK
$p.Write("S 240 231`n"); Start-Sleep -Milliseconds 500   # SETUP
$p.Write("S 150 200`n"); Start-Sleep -Milliseconds 600   # RESET (row 8)
$p.Write("S 150 210`n"); Start-Sleep -Milliseconds 500   # RESUME (row 9)
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 3) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 120 }
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[radio\]|\[menu\]' }
