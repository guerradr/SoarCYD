$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.ReadTimeout = 400
$p.Open()
$p.DtrEnable = $true; $p.RtsEnable = $true
Start-Sleep -Milliseconds 150
$p.DtrEnable = $false; $p.RtsEnable = $false
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 6) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 150
}
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match 'SoarCYD|PicaSim|chip=|\[boot\]|\[wind\]|\[dsm\]|Micro|Weasel|Ridge' } | Select-Object -First 10
