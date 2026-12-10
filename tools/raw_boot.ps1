$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.ReadTimeout = 500
$p.Open()
$p.DtrEnable = $true; $p.RtsEnable = $true
Start-Sleep -Milliseconds 200
$p.DtrEnable = $false; $p.RtsEnable = $false
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 8) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 120
}
$p.Close()
$t = $sb.ToString()
"bytes: $($t.Length)"
$t.Substring(0, [Math]::Min(1200, $t.Length))
