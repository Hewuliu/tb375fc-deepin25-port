param(
  [string]$bash = "",
  [string]$scriptFile = "",
  [int]$timeout = 60,
  [string]$outFile = ""
)
# Robust serial command runner: the bash text is sent base64-encoded, so no quoting problems.
if ($scriptFile) { $bash = [IO.File]::ReadAllText($scriptFile) }
$bash = $bash -replace "`r`n", "`n"
if (-not $bash.EndsWith("`n")) { $bash += "`n" }

$dev = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VID_1D6B&PID_0104&MI_00' }
if (-not $dev -or $dev.FriendlyName -notmatch '\((COM\d+)\)') { "BUNTOS serial port not present"; exit 1 }
$port = $Matches[1]
$sp = New-Object System.IO.Ports.SerialPort $port, 115200, 'None', 8, 'One'
$sp.ReadTimeout = 500; $sp.DtrEnable = $true; $sp.RtsEnable = $true
$sp.Open()
Start-Sleep -Milliseconds 200
[void]$sp.ReadExisting()
$sp.Write("stty -echo 2>/dev/null`n")
Start-Sleep -Milliseconds 150

$b64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($bash))
$chunk = 1500
$sp.Write("rm -f /run/ser.b64`n"); Start-Sleep -Milliseconds 80
for ($i = 0; $i -lt $b64.Length; $i += $chunk) {
  $part = $b64.Substring($i, [Math]::Min($chunk, $b64.Length - $i))
  $sp.Write("echo -n $part >> /run/ser.b64`n")
  Start-Sleep -Milliseconds 45
}
$sp.Write("base64 -d /run/ser.b64 > /run/ser.sh && bash /run/ser.sh; echo __RC=`$?__`n")

$sb = New-Object System.Text.StringBuilder
$t = (Get-Date).AddSeconds($timeout)
while ((Get-Date) -lt $t) {
  Start-Sleep -Milliseconds 150
  [void]$sb.Append($sp.ReadExisting())
  if ($sb.ToString() -match "__RC=\d+__") { break }
}
Start-Sleep -Milliseconds 100
[void]$sb.Append($sp.ReadExisting())
$sp.Write("stty echo 2>/dev/null`n")
$sp.Close()
$s = ($sb.ToString() -replace "`r", "") -replace "\x1b\[[0-9;?]*[a-zA-Z]", ""
$s = $s -replace "\x1b\][^\x07]*\x07", ""
if ($outFile) { [IO.File]::WriteAllText($outFile, $s, (New-Object System.Text.UTF8Encoding $false)) }
$s
