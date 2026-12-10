$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
$p.Write("4")
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 22) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 100 }
$p.Close()
$air = ([regex]::Matches($sb.ToString(), 'air ([+-][\d.]+)')) | ForEach-Object { [double]$_.Groups[1].Value }
$raster = ([regex]::Matches($sb.ToString(), 'raster ([\d.]+)')) | ForEach-Object { [double]$_.Groups[1].Value }
$fps = ([regex]::Matches($sb.ToString(), 'fps (\d+)')) | ForEach-Object { [int]$_.Groups[1].Value } | Where-Object { $_ -gt 0 }
"frames {0}  air max {1:N1} m/s  air min {2:N1}  raster avg {3:N1} ms  fps avg {4:N0}" -f $air.Count, ($air | Measure-Object -Maximum).Maximum, ($air | Measure-Object -Minimum).Minimum, ($raster | Measure-Object -Average).Average, ($fps | Measure-Object -Average).Average
