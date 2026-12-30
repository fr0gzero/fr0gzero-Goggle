# Signs in to Meross once, to get the key that the "Heater" smart plug wants. The password goes to Meross and nowhere else, and is never written down.
# What stays is goggles\plug.json: the plug's address and that key, so Claude can switch it over your own network.
param([string]$PlugIp = '', [switch]$Test)
if (-not $PlugIp) { try { $PlugIp = (Get-Content (Join-Path $PSScriptRoot 'plug.json') -Raw | ConvertFrom-Json).ip } catch { } }
if (-not $PlugIp) { $PlugIp = (Read-Host "The plug's address on your network").Trim() }
try { . (Join-Path $PSScriptRoot 'matrix.ps1') } catch {
    function Mx-Start($n, $l) { }; function Mx-Line($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }; function Mx-Banner($n) { Write-Host "  $n" -ForegroundColor Green }
}
$ErrorActionPreference = 'Stop'
try { [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12 } catch { }
function Md5([string]$s) {
    $m = [Security.Cryptography.MD5]::Create()
    try { -join ($m.ComputeHash([Text.Encoding]::UTF8.GetBytes($s)) | ForEach-Object { $_.ToString('x2') }) } finally { $m.Dispose() }
}
function Now-Ms { [int64]([DateTime]::UtcNow - [DateTime]'1970-01-01').TotalMilliseconds }
function Ask-Meross($url, $params, $token) {
    $t = Now-Ms; $n = -join (1..16 | ForEach-Object { 'ABCDEFGHJKLMNPQRSTUVWXYZ0123456789'[(Get-Random -Maximum 34)] })
    $p = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes(($params | ConvertTo-Json -Compress -Depth 5)))
    $body = @{ params = $p; sign = (Md5 ('23x17ahWarFH6w29' + $t + $n + $p)); timestamp = $t; nonce = $n } | ConvertTo-Json -Compress
    $auth = if ($token) { "Basic $token" } else { 'Basic' }
    $r = [Net.HttpWebRequest]::Create($url)
    $r.Method = 'POST'; $r.ContentType = 'application/json'; $r.UserAgent = 'MerossIOT/0.4.10.4'; $r.Timeout = 20000
    foreach ($h in @{ Authorization = $auth; vender = 'meross'; AppVersion = '0.4.10.4'; AppType = 'MerossIOT'; AppLanguage = 'EN' }.GetEnumerator()) { $r.Headers.Add($h.Key, $h.Value) }
    $b = [Text.Encoding]::UTF8.GetBytes($body); $s = $r.GetRequestStream(); $s.Write($b, 0, $b.Length); $s.Close()
    $a = $r.GetResponse(); $rd = New-Object IO.StreamReader($a.GetResponseStream()); $x = $rd.ReadToEnd(); $rd.Close(); $a.Close()
    $x | ConvertFrom-Json
}
function Ask-Plug($ip, $key) {
    $id = Md5 ([guid]::NewGuid().ToString()); $t = [int64]((Now-Ms) / 1000)
    $b = @{ header = @{ messageId = $id; method = 'GET'; from = "http://$ip/config"; namespace = 'Appliance.System.All'; timestamp = $t; sign = (Md5 ($id + $key + $t)); payloadVersion = 1 }; payload = @{} } | ConvertTo-Json -Compress -Depth 5
    Invoke-RestMethod -Uri "http://$ip/config" -Method Post -ContentType 'application/json' -Body $b -TimeoutSec 8
}
Mx-Start 'PLUG LOGIN' @('Hello, fr0g.', 'One password, then I can reach the plug.')
Mx-Banner 'PLUG LOGIN'
Write-Host ''
Mx-Line 'Type your Meross app login here. The password does not show while you type.' 'Yellow'
Mx-Line 'It goes to Meross only. It is not saved, and Claude never sees it.'
Write-Host ''
$site = 'https://iotx-ap.meross.com'; $mfa = $null; $me = [guid]::NewGuid().ToString()
$mail = if ($Test) { 'nobody@example.com' } else { (Read-Host '  Email').Trim() }
if ($Test) { $hash = Md5 'x' } else {
    $sec = Read-Host '  Password' -AsSecureString
    $ptr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec)
    try { $hash = Md5 ([Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr)) } finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr) }
}
$d = $null
for ($go = 0; $go -lt 4 -and -not $d; $go++) {
    $q = [ordered]@{ email = $mail; password = $hash; accountCountryCode = 'au'; encryption = 1; agree = 0; mobileInfo = @{ deviceModel = 'PC'; mobileOsVersion = '10'; mobileOs = 'Windows'; uuid = $me; carrier = '' } }
    if ($mfa) { $q.mfaCode = $mfa }
    try { $a = Ask-Meross "$site/v1/Auth/signIn" $q $null } catch { Mx-Line "RESULT: MEROSS DID NOT ANSWER. $($_.Exception.Message)" 'Red'; exit 1 }
    switch ([int]$a.apiStatus) {
        0 { $d = $a.data }
        1030 { $site = [string]$a.data.domain; if ($site -notmatch '^https?://') { $site = "https://$site" }; if ($site -notmatch '^https://[a-z0-9.-]+\.meross\.com/?$') { Mx-Line 'RESULT: MEROSS SENT ME SOMEWHERE ODD. Stopped.' 'Red'; exit 1 }; $site = $site.TrimEnd('/') }
        1033 { $mfa = (Read-Host '  Meross wants the code from your two-step login').Trim() }
        1032 { $mfa = (Read-Host '  That code was wrong. Once more').Trim() }
        { $_ -in 1002, 1004, 1005, 1006, 1008 } { Mx-Line 'RESULT: WRONG EMAIL OR PASSWORD. Run it again. If you use Apple or Google to sign in to Meross, tell Claude.' 'Red'; exit 1 }
        default { Mx-Line "RESULT: MEROSS SAID NO, number $($a.apiStatus). Tell Claude that number." 'Red'; exit 1 }
    }
}
$hash = $null
if (-not $d -or -not $d.key) { Mx-Line 'RESULT: NO LUCK. Tell Claude.' 'Red'; exit 1 }
try { [void](Ask-Meross "$site/v1/Profile/logout" @{} $d.token) } catch { }     # signed out again: only the key is needed
$ok = $false; $said = ''
try { $r = Ask-Plug $PlugIp $d.key; $ok = [bool]$r.payload.all; if (-not $ok) { $said = $r.payload.error.detail } } catch { $said = $_.Exception.Message }
if (-not $ok) { Mx-Line "RESULT: SIGNED IN, BUT THE PLUG AT $PlugIp SAYS NO: $said. Tell Claude." 'Red'; exit 1 }
$on = [int]($r.payload.all.digest.togglex | Select-Object -First 1).onoff
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'plug.json'), (@{ ip = $PlugIp; key = $d.key } | ConvertTo-Json -Compress))
Mx-Line ("RESULT: GOT IT. The plug is " + $(if ($on) { 'ON' } else { 'OFF' }) + '. Nothing was switched. Tell Claude "plug done".') 'Green'
exit 0
