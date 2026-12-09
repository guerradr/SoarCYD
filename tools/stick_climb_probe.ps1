$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$p.Write("R"); Start-Sleep -Milliseconds 1500   # fresh launch
$sb = New-Object System.Text.StringBuilder
$p.Write("S 86 120`n")
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 8) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 150
}
$p.Write("X`n")
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | ForEach-Object {
  if ($_ -match 'pos ([-\d.]+) ([-\d.]+) ([-\d.]+) speed') { "altitude $($matches[3]) m, speed $(($_ -split 'speed ')[1].Split(' ')[0])" }
}
