$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open()
Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
$tick = 0
$sent = @{}
while ($sw.Elapsed.TotalSeconds -lt 50) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  $t = $sw.Elapsed.TotalSeconds
  if ($t -gt 4 -and -not $sent['open']) { $p.Write("S 240 231`n"); $sent['open']=$true }
  if ($t -gt 5 -and -not $sent['rel'])  { $p.Write("X`n"); $sent['rel']=$true }
  # then nothing at all for 15 s: the idle timer must close the menu
  if ($t -gt 21 -and -not $sent['stick']) { $p.Write("S 86 120`n"); $sent['stick']=$true }
  if ($t -gt 40 -and -not $sent['rel2']) { $p.Write("X`n"); $sent['rel2']=$true }
  Start-Sleep -Milliseconds 200
}
$p.Close()
$out = $sb.ToString()
($out -split "`r?`n") | Where-Object { $_ -match '\[boot\]|\[touch\]|\[menu\]|\[disp\]|rst:0x|PANIC' } | Select-Object -First 20
"--- sim (pos should change after the idle close) ---"
($out -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -First 3
($out -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 2
