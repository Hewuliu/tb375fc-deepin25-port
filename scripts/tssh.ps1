param(
  [string]$bash = "",
  [string]$scriptFile = "",
  [string]$hostIp = "172.16.42.1"
)
# Run a bash script on the tablet over SSH.
# The script is base64-encoded and fed via a temp file (cmd < redirect), so quoting and CRLF can't break it.
if ($scriptFile) { $bash = [IO.File]::ReadAllText($scriptFile) }
$bash = $bash -replace "`r`n", "`n"
if (-not $bash.EndsWith("`n")) { $bash += "`n" }
$b64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($bash))
$tmp = [IO.Path]::GetTempFileName()
[IO.File]::WriteAllText($tmp, $b64 + "`n", (New-Object Text.ASCIIEncoding))
try {
  cmd /c "ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR root@$hostIp `"base64 -d | bash`" < `"$tmp`""
} finally {
  Remove-Item $tmp -ErrorAction SilentlyContinue
}
