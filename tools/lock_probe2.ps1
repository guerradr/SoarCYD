$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
function Collect([int]$ms) {
  $sb = New-Object System.Text.StringBuilder
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalMilliseconds -lt $ms) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 80 }
  return $sb.ToString()
}
function LastMenu($t) { (($t -split "`r?`n") | Where-Object { $_ -match '\[menu\]' } | Select-Object -Last 1) }
function LastHeap($t) { (($t -split "`r?`n") | Where-Object { $_ -match '\[sim\] pos' } | Select-Object -Last 1) -replace '.*heap (\d+).*','heap $1' }
$p.Write("1"); [void](Collect 1200)
$p.Write("V"); $r = Collect 1200; "after V on Meadow:      " + (LastMenu $r)
$p.Write("6"); $r = Collect 1200; "after entering photo:   " + (LastMenu $r) + "  " + (LastHeap $r)
$p.Write("1"); $r = Collect 1200; "after leaving photo:    " + (LastMenu $r) + "  " + (LastHeap $r)
$p.Close()
