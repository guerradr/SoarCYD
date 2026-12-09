$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 80) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 200
}
$p.Close()
$lines = ($sb.ToString() -split "`r?`n") | Where-Object { $_ -match 'air ' }
"sim lines with air: $($lines.Count)"
$best = 0.0; $bestLine = ''
foreach ($l in $lines) {
  if ($l -match 'air ([+-]?[0-9.]+)') { $v = [double]$matches[1]; if ($v -gt $best) { $best = $v; $bestLine = $l } }
}
"strongest air seen: $best"
$bestLine
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[score\]' } | Select-Object -Last 2
