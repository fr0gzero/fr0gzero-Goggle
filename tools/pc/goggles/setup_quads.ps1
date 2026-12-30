param([string]$Port = '')
# For each quad plugged in over USB: read it, back it up, set the shared switches and rates, read it back and check.
# The tune goes to stock and the video power to maximum; motor idle, motor and board settings stay. Any refused setting means nothing is saved on that quad. Unknown quads are only read.
# The green look. Without it the tool works just the same, in plain text
try { . (Join-Path $PSScriptRoot 'matrix.ps1') } catch {
    function Mx-Start($n, $l) { }; function Mx-Line($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }; function Mx-Banner($n) { Write-Host "  $n" -ForegroundColor Green }
    function Mx-Item($k, $t) { Write-Host "  $k  $t" }; function Mx-Ask($t) { Read-Host $t }; function Mx-Bar($p, $t) { Write-Host ("`r  {0,3:n0} %  {1}          " -f (100 * $p), $t) -NoNewline }; function Mx-Open($t) { }
}
$Down = Split-Path $PSScriptRoot -Parent
$Out = Join-Path $Down 'quad_audit'
if (-not (Test-Path $Out)) { New-Item -ItemType Directory $Out | Out-Null }
$Log = Join-Path $Out 'log.txt'
function Say($t, $c = 'Gray') { Mx-Line $t $c; Add-Content $Log ("{0:HH:mm:ss} {1}" -f (Get-Date), $t) }
function Frog($n) { try { $f = Join-Path (Join-Path $Down 'goggles\sounds') "$n.wav"; if (Test-Path $f) { (New-Object System.Media.SoundPlayer $f).Play() } } catch { } }
function Find-Port {
    if ($Port) { return $Port }
    $d = Get-CimInstance Win32_PnPEntity | Where-Object { $_.PNPDeviceID -match 'VID_(0483|2E3C)&PID_5740' -and $_.Name -match '\((COM\d+)\)' } | Select-Object -First 1
    if ($d -and $d.Name -match '\((COM\d+)\)') { return $Matches[1] }
    return ''
}
function Ask($s, [string]$cmd, [int]$quiet = 250, [int]$max = 6000) {
    $s.Write("$cmd`r`n"); $text = ''; $t0 = Get-Date; $last = $t0
    while (((Get-Date) - $t0).TotalMilliseconds -lt $max) {
        $r = $s.ReadExisting()
        if ($r) { $text += $r; $last = Get-Date }
        elseif ($text -match '\n# $' -and ((Get-Date) - $last).TotalMilliseconds -gt $quiet) { break }
        Start-Sleep -Milliseconds 5
    }
    return $text
}
function Open-Quad($p) {
    $s = New-Object System.IO.Ports.SerialPort $p, 115200
    $s.ReadTimeout = 300; $s.WriteTimeout = 2000; $s.ReadBufferSize = 65536
    $s.Open(); try { $s.DtrEnable = $true } catch { }
    Start-Sleep -Milliseconds 300; $s.DiscardInBuffer(); $s.Write("#`r`n"); Start-Sleep -Milliseconds 900; [void]$s.ReadExisting()
    return $s
}
function Read-Quad($s) {
    $text = Ask $s 'version'
    if ($text -notmatch 'Betaflight') { return '' }
    foreach ($c in 'status', 'tasks', 'diff all', 'dump rates', 'diff profile defaults', 'diff master defaults', 'rateprofile', 'profile', 'get failsafe', 'get small_angle', 'get airmode', 'get motor_', 'get align_board', 'get ledstrip', 'get pinio', 'get vbat', 'get vtx', 'get throttle_limit', 'aux', 'adjrange', 'serial', 'rxfail') {
        $text += "`r`n######## $c`r`n" + (Ask $s $c 400 25000)
    }
    return $text
}
function Part($t, $c) { if ($t -match ("(?s)######## " + [regex]::Escape($c) + "\r?\n(.*?)(\r?\n######## |$)")) { return $Matches[1] } return '' }
$Rates = [ordered]@{ rates_type = 'BETAFLIGHT'; roll_rc_rate = '65'; pitch_rc_rate = '65'; yaw_rc_rate = '55'; roll_srate = '74'; pitch_srate = '74'; yaw_srate = '74'; roll_expo = '10'; pitch_expo = '10'; yaw_expo = '10'; thr_mid = '50'; thr_expo = '0' }
$Power = @{ '4-1' = '4'; '5-1' = '2'; '6-1' = '4' }   # highest level on each: 400, 200 and 1000 mW
function Aux-Plan($t) {
    # arm: left 3-way middle + towards him | angle: middle | crash flip: SD | air mode: left trim
    $a = @('0 1 1300 2100 0 0', '1 1 1300 1700 0 0', '35 3 1700 2100 0 0', '28 7 1300 2100 0 0')   # mode, channel, from, to
    if ((Part $t 'get pinio') -notmatch '(?m)^pinio_box = .*\b40\b') { $a += '40 4 1700 2100 0 0' }   # the trigger, unless this board switches power to something with it
    return $a
}
function Check($t, $aux, $id) {
    $bad = @(); $have = [regex]::Matches((Part $t 'aux'), '(?m)^aux \d+ (.+?)\s*$') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -notmatch '^\d+ \d+ (\d+) \1 ' }
    foreach ($w in $aux) { if ($have -notcontains $w) { $bad += "switch missing: $w" } }
    foreach ($h in $have) { if ($aux -notcontains $h) { $bad += "extra switch: $h" } }
    $r = Part $t 'dump rates'
    foreach ($k in $Rates.Keys) { if ($r -notmatch ("(?m)^set $k = " + $Rates[$k] + '\s*$')) { $bad += "rate wrong: $k" } }
    $d = Part $t 'diff all'
    if ($d -notmatch '(?m)^feature -AIRMODE') { $bad += 'air mode is always on' }
    if ($d -notmatch ("(?m)^set craft_name = MK" + $id + '\s*$')) { $bad += 'name' }
    if ($d -notmatch ("(?m)^set vtx_power = " + $Power[$id] + '\s*$')) { $bad += 'video power' }
    if ((Part $t 'get small_angle') -notmatch 'small_angle = 180') { $bad += 'small_angle' }
    if ((Part $t 'diff profile defaults') -match '(?m)^set (?!profile_name)') { $bad += 'tune is not stock' }
    return $bad
}
$done = @(); $tries = 0
if (-not $Port) { Mx-Start 'QUAD SETUP' @('Hello, fr0g.', 'Listening on USB...') }
Mx-Banner 'QUAD SETUP'
Say ''
Say 'SETTING UP YOUR QUADS' 'Green'
Say 'No battery. Close Betaflight. Unplug the radio.'
Say 'Plug in one quad.' 'Yellow'
Frog 'hello'
while ($true) {
    $p = Find-Port
    if (-not $p) { Start-Sleep -Seconds 1; continue }
    Start-Sleep -Seconds 4
    $answered = $false
    $s = $null; $res = 'THAT ONE DID NOT ANSWER. Close Betaflight, unplug it and plug it back in.'; $col = 'Red'; $snd = 'oops'
    try {
        $s = Open-Quad $p
        Say 'Reading it...'
        $t = Read-Quad $s
        if ($t -and $t -match '######## diff all[\s\S]*?\nsave') {
            $answered = $true
            $name = 'unnamed'; if ($t -match '(?m)^set craft_name = ([^\r\n]+)') { $name = $Matches[1].Trim() }
            $id = ''; if ($name -match '^mk[ _-]?([456])[ _-]?1$') { $id = $Matches[1] + '-1' }
            if ($name -eq 'unnamed' -and $t -match 'TBS_LUCID_FC') { $id = '6-1'; $name = 'MK6-1' }
            $file = ($name -replace '[^\w.-]', '_')
            Set-Content (Join-Path $Out ("{0}_before_{1:yyyyMMdd_HHmmss}.txt" -f $file, (Get-Date))) $t
            Say "This is $name. Backed up."
            if (-not $id) { $res = "READ $name BUT CHANGED NOTHING. I don't know that name."; $col = 'Yellow'; $snd = 'hmm' }
            else {
                $name = "MK$id"; $aux = @(Aux-Plan $t); $cmds = @()
                for ($i = 0; $i -lt 20; $i++) { if ($i -lt $aux.Count) { $cmds += "aux $i $($aux[$i])" } else { $cmds += "aux $i 0 0 900 900 0 0" } }
                $cmds += 'feature -AIRMODE'; $cmds += 'set small_angle = 180'; $cmds += "set craft_name = $name"; $cmds += 'set pilot_name = FR0G'; $cmds += "set vtx_power = $($Power[$id])"
                foreach ($m in [regex]::Matches((Part $t 'diff profile defaults'), '(?m)^#set (?!profile_name)(\w+ = [^\r\n]+?)\s*$')) { $cmds += 'set ' + $m.Groups[1].Value }
                $rp = 0; if ((Part $t 'rateprofile') -match '(?m)^rateprofile (\d)\s*$') { $rp = [int]$Matches[1] }
                foreach ($n in 0..3) { $cmds += "rateprofile $n"; foreach ($k in $Rates.Keys) { $cmds += "set $k = $($Rates[$k])" } }
                $cmds += "rateprofile $rp"
                Say 'Setting it up...'
                $err = @(); $rec = @()
                foreach ($c in $cmds) { $r = Ask $s $c 15 3000; $rec += $r; if ($r -match '###ERROR|INVALID|UNKNOWN|OUTSIDE' -or $r -notmatch '\n# $') { $err += $c } }
                Set-Content (Join-Path $Out "$($file)_sent.txt") $rec
                if ($err.Count) { Say ("  refused: " + ($err -join ' | ')) 'Red'; $res = "$name REFUSED A SETTING. Nothing was saved on it."; try { $s.Write("exit`r`n") } catch { } }
                else {
                    $s.Write("save`r`n"); Start-Sleep -Milliseconds 800; try { $s.Close() } catch { }; $s = $null
                    Say 'Saved. It restarts, then I check it...'
                    Start-Sleep -Seconds 5; $t2 = ''
                    for ($try = 0; $try -lt 6 -and -not $t2; $try++) {
                        try { $p = Find-Port; if ($p) { $s = Open-Quad $p; $t2 = Read-Quad $s } } catch { }
                        if (-not $t2) { if ($s) { try { $s.Close() } catch { }; $s = $null }; Start-Sleep -Seconds 2 }
                    }
                    if (-not $t2) { $res = "$name WAS SAVED BUT DID NOT COME BACK TO BE CHECKED. Unplug it and plug it back in." }
                    else {
                        Set-Content (Join-Path $Out "$($file)_after.txt") $t2
                        $bad = @(Check $t2 $aux $id)
                        if ($bad.Count) { $res = "$name IS NOT RIGHT YET: " + ($bad -join '; ') + '. Do not fly it.' }
                        else { $res = "$name IS DONE AND CHECKED. Unplug it and plug in the next one."; $col = 'Green'; $snd = 'done'; $done += $name }
                    }
                }
            }
        }
        if ($s) { try { $s.Write("exit`r`n"); Start-Sleep -Milliseconds 300 } catch { } }
    } catch { Say "  ($($_.Exception.Message))" } finally { if ($s) { try { $s.Close() } catch { } } }
    if (-not $answered -and $tries -lt 4) { $tries++; Say '  It dropped out. Trying again, leave it plugged in...'; Start-Sleep -Seconds 2; continue }
    $tries = 0
    Say "RESULT: $res" $col; Frog $snd
    if ($done.Count) { Say "Done so far: $($done -join ', '). Close this window when you've done them all." }
    if ($Port) { break }
    $gone = 0
    while ($gone -lt 3) { Start-Sleep -Seconds 1; if (Find-Port) { $gone = 0 } else { $gone++ } }
    Say 'Ready for the next quad.' 'Yellow'
}
