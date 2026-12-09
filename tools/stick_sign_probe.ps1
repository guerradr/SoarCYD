$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
$sb = New-Object System.Text.StringBuilder
# Finger UP on the virtual stick for 6 s, then release.
$p.Write("S 86 120`n")
$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt 6) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 150
}
$p.Write("X`n")
Start-Sleep -Seconds 1
$sw.Restart()
while ($sw.Elapsed.TotalSeconds -lt 3) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  Start-Sleep -Milliseconds 150
}
$p.Close()
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[touch\]' }
"--- vz while the stick was up ---"
($sb.ToString() -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | ForEach-Object {
  if ($_ -match 'pos [-\d.]+ [-\d.]+ [-\d.]+ speed ([-\d.]+)') { }
  if ($_ -match 'speed ([\d.]+) heap') { $sp = $matches[1] }
  if ($_ -match 'air ([+-]?[\d.]+)') { $air = $matches[1] }
  "speed $sp air $air"
}
