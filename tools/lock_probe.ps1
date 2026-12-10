$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
function Collect([int]$ms) {
  $sb = New-Object System.Text.StringBuilder
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalMilliseconds -lt $ms) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 80 }
  return $sb.ToString()
}
$p.Write("6"); [void](Collect 1500)
"--- on the photofield, press V (view toggle) ---"
$p.Write("V"); $r = Collect 1200
($r -split "`r?`n") | Where-Object { $_ -match '\[menu\]' } | Select-Object -Last 1
"--- switch to a ridge site ---"
$p.Write("1"); $r = Collect 1200
($r -split "`r?`n") | Where-Object { $_ -match '\[menu\]' } | Select-Object -Last 1
$p.Close()
