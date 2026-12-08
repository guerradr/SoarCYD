$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 400
$p.Open()
Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$keys = @('M','P','2','M','3','M','1','M','P','P','R')
$sw = [Diagnostics.Stopwatch]::StartNew()
$i = 0
while ($sw.Elapsed.TotalSeconds -lt 25) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  if ($i -lt $keys.Count -and $sw.Elapsed.TotalSeconds -gt (2 + $i*2)) {
    $p.Write($keys[$i]); $i++
  }
  Start-Sleep -Milliseconds 100
}
$p.Close()
$sb.ToString()
