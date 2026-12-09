$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 500
function Collect([int]$ms) {
  $sb = New-Object System.Text.StringBuilder
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalMilliseconds -lt $ms) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 100 }
  return $sb.ToString()
}
$p.Write("4"); [void](Collect 4000)
$withPhoto = Collect 12000
$p.Write("F"); [void](Collect 1500)
$without = Collect 12000
$p.Close()
function Raster($text) {
  $vals = ([regex]::Matches($text, 'raster ([\d.]+)')) | ForEach-Object { [double]$_.Groups[1].Value }
  if ($vals.Count -eq 0) { return "none" }
  $avg = ($vals | Measure-Object -Average).Average
  $fps = ([regex]::Matches($text, 'fps (\d+)')) | ForEach-Object { [int]$_.Groups[1].Value } | Where-Object { $_ -gt 0 }
  $f = if ($fps.Count) { ($fps | Measure-Object -Average).Average } else { 0 }
  "raster avg {0:N1} ms over {1} frames, fps {2:N0}" -f $avg, $vals.Count, $f
}
"--- photofield on ---";  Raster $withPhoto
"--- photofield off ---"; Raster $without
