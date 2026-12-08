$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 300
$p.Open(); Start-Sleep -Milliseconds 400
$p.Write("Y")
Start-Sleep -Seconds 5
$p.Close()
Write-Output "bars pushed at 80 MHz for 5 s"
