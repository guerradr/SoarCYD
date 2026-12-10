$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 300
$p.Write("S 240 231`n"); Start-Sleep -Milliseconds 500
$p.Write("X`n"); Start-Sleep -Milliseconds 200
$p.Close()
Write-Output "menu opened"
