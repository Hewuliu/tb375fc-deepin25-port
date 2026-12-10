param([string]$cmd, [int]$timeout = 60, [string]$save = "")
$dev = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VID_1D6B&PID_0104&MI_00' }
if (-not $dev -or $dev.FriendlyName -notmatch '\((COM\d+)\)') { "BUNTOS serial port not present"; exit 1 }
$port = $Matches[1]
$sp = New-Object System.IO.Ports.SerialPort $port, 115200, 'None', 8, 'One'
$sp.ReadTimeout = 500; $sp.DtrEnable = $true; $sp.RtsEnable = $true
$sp.Open()
Start-Sleep -Milliseconds 200
$sp.ReadExisting() | Out-Null
$sp.Write("stty -echo 2>/dev/null; " + $cmd + "; echo __RC=`$?__" + "`n")
$sb = New-Object System.Text.StringBuilder
$t = (Get-Date).AddSeconds($timeout)
while ((Get-Date) -lt $t) {
  Start-Sleep -Milliseconds 200
  [void]$sb.Append($sp.ReadExisting())
  if ($sb.ToString() -match "__RC=\d+__") { break }
}
$sp.Write("stty echo 2>/dev/null`n")
$sp.Close()
$s = ($sb.ToString() -replace "`r", "") -replace "\x1b\[6n", ""
if ($save) { [IO.File]::WriteAllText($save, $s, (New-Object System.Text.UTF8Encoding $false)) }
$s
