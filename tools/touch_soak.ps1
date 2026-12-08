$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open()
Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder
$sw = [Diagnostics.Stopwatch]::StartNew()
$tick = 0
# Synthetic finger: tap MENU, RESET row, RESUME, then hold the stick and drag.
$script = @(
  @{t=3;  s='S 20 232'},
  @{t=5;  s='X'},
  @{t=7;  s='S 150 177'},   # RESET row
  @{t=9;  s='X'},
  @{t=11; s='S 150 200'},   # RESUME row
  @{t=13; s='X'},
  @{t=15; s='S 86 128'},    # stick up
  @{t=25; s='S 130 168'},   # stick right
  @{t=35; s='S 40 200'},    # stick down-left
  @{t=45; s='X'},
  @{t=60; s='S 20 232'},
  @{t=62; s='X'}
)
$i = 0
while ($sw.Elapsed.TotalSeconds -lt 90) {
  try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}
  $t = $sw.Elapsed.TotalSeconds
  if ($i -lt $script.Count -and $t -ge $script[$i].t) {
    $p.Write($script[$i].s + "`n"); $i++
  }
  Start-Sleep -Milliseconds 200
}
$p.Close()
$out = $sb.ToString()
"--- boot + touch + any panic ---"
($out -split "`r?`n") | Where-Object { $_ -match '\[boot\]|\[touch\]|\[disp\]|rst:0x|PANIC|Guru|assert|Backtrace|abort|PicaSim CYD' } | Select-Object -First 30
"--- last sim lines ---"
($out -split "`r?`n") | Where-Object { $_ -match '\[sim\]' } | Select-Object -Last 4
