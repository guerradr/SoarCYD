$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 14) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 150 }
$p.Write("V"); Start-Sleep -Milliseconds 300
$sw.Restart()
while ($sw.Elapsed.TotalSeconds -lt 10) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 150 }
$p.Write("V"); Start-Sleep -Milliseconds 500
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 6
