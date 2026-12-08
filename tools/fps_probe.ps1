$p = New-Object System.IO.Ports.SerialPort COM5,115200,None,8,one
$p.DtrEnable = $false; $p.RtsEnable = $false; $p.ReadTimeout = 3000
$p.Open(); Start-Sleep -Milliseconds 2500
$p.DiscardInBuffer(); Start-Sleep -Seconds 4
$all = $p.ReadExisting()
($all -split "`r?`n") | Where-Object { $_ -match '\[sim\]|PicaSim|sim\]' } | Select-Object -Last 4
$p.Close()
