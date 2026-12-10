$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$p.Write("Z")   # window off
Start-Sleep -Milliseconds 900
$p.Close()
Write-Output "window off"
