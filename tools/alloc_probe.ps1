$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 800
function Drain([int]$ms) {
  $sb = New-Object System.Text.StringBuilder
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalMilliseconds -lt $ms) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 80 }
  return $sb.ToString()
}
"--- boot ---"
(Drain 500) -split "`r?`n" | Where-Object { $_ -match '\[photo\]|\[render\]|\[mem\]' } | Select-Object -First 4
"--- press 6 ---"
$p.Write("6"); (Drain 1000) -split "`r?`n" | Where-Object { $_ -match '\[photo\]|\[render\]' } | Select-Object -First 3
"--- press 1 ---"
$p.Write("1"); (Drain 1000) -split "`r?`n" | Where-Object { $_ -match '\[photo\]|\[render\]' } | Select-Object -First 3
$p.Close()
