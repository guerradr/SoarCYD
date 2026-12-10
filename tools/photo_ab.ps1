$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 600
function Collect([int]$ms) {
  $sb = New-Object System.Text.StringBuilder
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalMilliseconds -lt $ms) { try { $s = $p.ReadExisting(); if ($s) { [void]$sb.Append($s) } } catch {}; Start-Sleep -Milliseconds 80 }
  return $sb.ToString()
}
function Rasters($text) {
  ([regex]::Matches($text, 'raster ([\d.]+)')) | ForEach-Object { [double]$_.Groups[1].Value }
}
# Both phases relaunch the site, so the camera and the visible slope match.
$p.Write("5"); [void](Collect 1600); $a = Rasters (Collect 1800)
$p.Write("5"); Start-Sleep -Milliseconds 120; $p.Write("F"); [void](Collect 1600); $b = Rasters (Collect 1800)
$p.Close()
"photo on : {0}" -f (($a | Select-Object -Last 3) -join ', ')
"photo off: {0}" -f (($b | Select-Object -Last 3) -join ', ')
