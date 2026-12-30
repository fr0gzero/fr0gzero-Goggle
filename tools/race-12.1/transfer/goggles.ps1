# fr0gOS: talks to the goggles over Wi-Fi. Waits for them, finds them, retries. Started by BENCH.cmd
param([string]$Do = '')
$ErrorActionPreference = 'Stop'
$Tool = $PSScriptRoot
$Existing = 'D:\Downloads\goggles'
$Library = 'D:\Downloads\AR_card_fix'
$Down = Split-Path $Tool -Parent
$Res = Join-Path $Down 'AR_results'
$Win = $env:OS -eq 'Windows_NT'
$HomeDir = if ($Win) { $env:USERPROFILE } else { $env:HOME }
$Key = Join-Path (Join-Path $HomeDir '.ssh') 'goggles_key'
$Null0 = if ($Win) { 'nul' } else { '/dev/null' }
$IpFile = Join-Path $Tool 'goggles_ip.txt'
$Log = Join-Path $Res 'goggles_tool.txt'
$Opt = "-i ""$Key"" -o HostKeyAlgorithms=+ssh-rsa -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=8 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 -o HostKeyAlias=fr0g-goggles -o StrictHostKeyChecking=yes -o LogLevel=ERROR"
# The green look. Without it the tool works just the same, in plain text
function Mx-Clear { Write-Host '' }
if ($true) {
    function Mx-Start($n, $l) { }; function Mx-Line($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }; function Mx-Banner($n) { Write-Host "  $n" -ForegroundColor Green }
    function Mx-Item($k, $t) { Write-Host "  $k  $t" }; function Mx-Ask($t) { Read-Host $t }; function Mx-Bar($p, $t) { Write-Host ("`r  {0,3:n0} %  {1}          " -f (100 * $p), $t) -NoNewline }; function Mx-Open($t) { }; function Mx-Live($p, $t, $f) { Mx-Bar ([Math]::Max(0.0, $p)) $t }
}
$script:Ip = $null
$script:HaveLogs = $false
if (-not (Test-Path $Res)) { New-Item -ItemType Directory $Res | Out-Null }

function Note($t) { try { Add-Content $Log ("{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $t) } catch { } }
function Frog($n, $wait = $false) {   # a little frog pond for what just happened; no sound is never a reason to stop
    if (-not $Win) { return }
    try {
        $f = Join-Path (Join-Path $Tool 'sounds') "$n.wav"
        if (-not (Test-Path $f)) { return }
        $script:Pond = New-Object System.Media.SoundPlayer $f
        if ($wait) { $script:Pond.PlaySync() } else { $script:Pond.Play() }
    } catch { }
}
function Say($t, $c = 'Gray') {
    Mx-Line $t $c; Note $t
    if ($t -match '^\s*RESULT:' -and $c -ne 'Gray') {
        if ($c -eq 'Red') { Frog 'oops' }
        elseif ($c -eq 'Yellow') { Frog 'hmm' }
        elseif ($t -match ' STARTED\.') { Frog 'ready' }
        elseif ($t -match 'IS ON THE CARD') { Frog 'done' }
        else { Frog 'got' }
    } elseif ($t -like 'Connected to the goggles*') { Frog 'found' }
}
function Script-For($line) {   # a command line goes through a small file: Windows PowerShell mangles quotes otherwise
    $ext = if ($Win) { 'cmd' } else { 'sh' }
    $f = Join-Path ([IO.Path]::GetTempPath()) ("fr0g_{0}_{1}.{2}" -f $PID, (Get-Random), $ext)
    if ($Win) { [IO.File]::WriteAllText($f, "@echo off`r`n$line`r`nexit /b %errorlevel%`r`n") } else { [IO.File]::WriteAllText($f, "$line`n") }
    return $f
}
function Run($line) {   # returns the exit code
    $f = Script-For $line
    try {
        if ($Win) { & $env:ComSpec /d /c $f | Out-Null } else { & bash $f | Out-Null }
        return $LASTEXITCODE
    } finally { Remove-Item $f -ErrorAction SilentlyContinue }
}
function Run-Live($line, $text) {   # the same, with something on the screen that moves, and how long it has been
    $f = Script-For $line
    try {
        $exe = if ($Win) { $env:ComSpec } else { 'bash' }
        $arg = if ($Win) { "/d /c ""$f""" } else { $f }
        $q = Start-Process $exe $arg -PassThru -NoNewWindow
        $null = $q.Handle   # without this Windows forgets the exit code
        $t0 = Get-Date; $n = 0
        while (-not $q.HasExited) {
            Mx-Live -1 ("{0}  {1:n0} s" -f $text, ((Get-Date) - $t0).TotalSeconds) ($n++)
            Start-Sleep -Milliseconds 120
        }
        $q.WaitForExit(); Mx-Clear
        return $q.ExitCode
    } finally { Remove-Item $f -ErrorAction SilentlyContinue }
}
function Ssh-Out($cmd, $stdin, $ip = $script:Ip) {   # what it printed, as lines; empty if there was no connection
    $o = [IO.Path]::GetTempFileName()
    $in = if ($stdin) { """$stdin""" } else { $Null0 }
    try {
        $c = Run "ssh $Opt root@$ip ""$cmd"" < $in > ""$o"" 2>&1"
        $t = @(Get-Content $o -ErrorAction SilentlyContinue)
        if ($c -eq 255) { Note ("ssh {0}: {1}" -f $ip, ($t -join ' / ')) }
        return , $t
    } finally { Remove-Item $o -ErrorAction SilentlyContinue }
}
function Open-Port($ips, $ms) {   # which of these answer on port 22, all asked at the same time
    $l = foreach ($i in $ips) { $c = New-Object Net.Sockets.TcpClient; try { [pscustomobject]@{ Ip = $i; C = $c; T = $c.ConnectAsync($i, 22) } } catch { $c.Close() } }
    $end = (Get-Date).AddMilliseconds($ms)
    while ((Get-Date) -lt $end -and @($l | Where-Object { -not $_.T.IsCompleted }).Count) { Start-Sleep -Milliseconds 50 }
    foreach ($x in $l) { if ($x.T.IsCompleted -and -not $x.T.IsFaulted -and $x.C.Connected) { $x.Ip }; try { $null = $x.T.Exception; $x.C.Close() } catch { } }
}
function Is-Goggles($ip) {
    $s = Ssh-Out 'sh -s' (Join-Path $Tool 'state.sh') $ip
    return ($s -contains 'GOGGLES')
}
function Connect-Goggles($wait = 240, $quiet = $false) {
    $known = @()
    if ($script:Ip) { $known += $script:Ip }
    if (Test-Path $IpFile) { $known += (Get-Content $IpFile -TotalCount 1).Trim() }
    $ipPath = Join-Path $Existing 'goggles_ip.txt'
    if ($env:FR0G_IP) { $known += $env:FR0G_IP }
    elseif (Test-Path -LiteralPath $ipPath) { $known += (Get-Content -LiteralPath $ipPath -TotalCount 1).Trim() }
    $known = @($known | Where-Object { $_ -cmatch '^\d{1,3}(\.\d{1,3}){3}$' -and [ipaddress]::TryParse($_,[ref]$null) } | Select-Object -Unique)
    if (-not $known.Count) { throw 'No known goggle IP. Set FR0G_IP to the goggle IPv4 address.' }
    $t0 = Get-Date; $told = $false; $hint = $false; $swept = $t0
    while ($true) {
        $s = [int]((Get-Date) - $t0).TotalSeconds
        $try = @(Open-Port $known 2500)
        foreach ($i in $try) {
            if (Is-Goggles $i) {
                if ($i -ne $script:Ip) { Set-Content $IpFile $i }
                $script:Ip = $i
                if ($told) { Write-Host '' }
                Note "connected to $i after $s s"
                if (-not $quiet) { Say "Connected to the goggles ($i)." 'Green' }
                return $true
            }
        }
        if ($s -ge $wait) { if ($told) { Write-Host '' }; Note "gave up after $s s"; return $false }
        if ($wait -le 1) { Start-Sleep -Seconds 1; continue }
        if (-not $told) { Write-Host 'Waiting for the goggles. After you turn them on, their Wi-Fi takes about 30 seconds ' -NoNewline; $told = $true } else { Write-Host '.' -NoNewline }
        if (-not $hint -and $s -ge 60) { Write-Host ''; Write-Host 'Still nothing. Are they on, with Wi-Fi on in their menu? Still trying ' -NoNewline -ForegroundColor Yellow; $hint = $true }
        Start-Sleep -Seconds 2
    }
}
function Need-Goggles {
    if (Connect-Goggles) { return $true }
    Say "RESULT: THE GOGGLES DIDN'T ANSWER for 4 minutes. Turn them off and on, wait for the menu, and try again. Nothing was changed." 'Red'
    return $false
}
function Get-State($files) {
    for ($i = 0; $i -lt 6; $i++) {
        $a = if ($files) { 'sh -s files' } else { 'sh -s' }
        $l = Ssh-Out $a (Join-Path $Tool 'state.sh')
        if ($l -contains 'STATE END') {
            $r = @{ Card = ''; Free = 0; Md5 = @{}; Boot = ''; Game = $false; Platform = ''; Stock = ''; Running = '' }
            foreach ($x in $l) {
                if ($x -match '^CARD (\w+)') { $r.Card = $Matches[1] }
                elseif ($x -match '^BOOT (\S+)') { $r.Boot = $Matches[1] }
                elseif ($x -match '^PLATFORM (\S+)') { $r.Platform = $Matches[1] }
                elseif ($x -match '^STOCK (\S+)') { $r.Stock = $Matches[1] }
                elseif ($x -match '^RUNNING ([0-9.]+)') { $r.Running = $Matches[1] }
                elseif ($x -match '^GAME ready') { $r.Game = $true }
                elseif ($x -match '^FREE (\d+)') { $r.Free = [int]$Matches[1] }
                elseif ($x -match '^MD5 (\S+) ([0-9a-f]{32})') { $r.Md5[$Matches[1]] = $Matches[2] }
            }
            return $r
        }
        if (-not (Connect-Goggles 90 $true)) { return $null }
    }
    return $null
}
function Card-Ok($s) {
    if ($s.Card -eq 'none') { Say 'RESULT: THERE IS NO SD CARD in the goggles.' 'Red'; return $false }
    if ($s.Card -ne 'ok') { Say 'RESULT: Cannot verify writable SD card. Check the card and try again.' 'Red'; return $false }
    return $true
}
function Md5($f) { return (Get-FileHash $f -Algorithm MD5).Hash.ToLower() }

function Wait-Restart($ver, $boot) {   # the new build only runs after a restart, and until then there is no game at all
    if (-not $boot) { return }
    Say 'NOT READY TO FLY YET. The game is off until you turn them off and on. I''ll tell you when it''s running...' 'Yellow'
    $t0 = Get-Date; $rang = $t0; $new = $false
    while (((Get-Date) - $t0).TotalMinutes -lt 15) {
        Start-Sleep -Seconds 2
        if (@(Open-Port @($script:Ip) 1500).Count -or ((Get-Date) - $rang).TotalSeconds -ge 40) {
            if (Connect-Goggles 1 $true) {
                $s = Get-State $false
                if ($s -and $s.Boot -and $s.Boot -ne $boot) {
                    if (-not $new) { $new = $true; Say 'They''ve restarted. Waiting for the game to start...' }
                    if ($s.Game -and $s.Running -eq $ver) {
                        Say "RESULT: $ver STARTED. Check the live picture, DVR and controls on the bench." 'Green'
                        return
                    }
                }
            }
        }
        if (-not $new -and ((Get-Date) - $rang).TotalSeconds -ge 40) {
            $rang = Get-Date; Say '  Waiting for Wi-Fi and the new startup. If you have not restarted the goggles, power them off and on.' 'Yellow'
            Frog 'nudge'
        }
    }
    Say "RESULT: Could not confirm startup of $ver. Check power and Wi-Fi, then use option 4 for diagnostics." 'Red'
}
function Do-Logs($quiet = $false) {
    $o = Join-Path $Res 'logs.txt'
    for ($i = 0; $i -lt 5; $i++) {
        $l = Ssh-Out 'sh -s' (Join-Path $Tool 'logs.sh')
        if ($l -contains 'LOGS BUSY') { Say 'Logs paused while the goggles are active. Retry after the quad is off.' 'Yellow'; return }
        if ($l -contains 'END OF LOGS') { Set-Content -LiteralPath $o -Value $l -Encoding UTF8; if (-not $quiet) { Say 'RESULT: GOT THE LOGS. Check AR_results/logs.txt.' 'Green' }; return }
        if (-not (Connect-Goggles 90 $true)) { break }
    }
    if (-not $quiet) { Say 'RESULT: THE LOGS DID NOT COME THROUGH. Try again.' 'Red' }
}
function Get-TransferScript {
    # Sent to sh over stdin. Only dd writes to stdout. Exit status conveys all errors.
    return @'
cd /mnt/extsd/DCIM/100HDZRO || exit 42
src=$1
expected=$2
block=$3
mode=$5
idle() {
    [ ! -e /tmp/now_recording ] || exit 41
    rec=$(tr -d '\000' </tmp/record.dat 2>/dev/null) || exit 42
    case "$rec" in 0) ;; 1) exit 41;; *) exit 42;; esac
    pidof record >/dev/null || exit 42
    [ "$mode" = guard ] || exit 42
    read -r then_s state < /tmp/fr0g_copy.state || exit 42
    case "$state" in idle) ;; busy) exit 41;; *) exit 42;; esac
    limit=1
    case "$then_s" in ''|*[!0-9]*) exit 42;; esac
    read -r now_s rest < /proc/uptime || exit 42
    now_s=${now_s%%.*}
    case "$now_s" in ''|*[!0-9]*) exit 42;; esac
    age=$((now_s - then_s))
    [ "$age" -ge 0 ] && [ "$age" -le "$limit" ] || exit 42
}
same_size() {
    [ -f "$src" ] && [ "$(ls -l "$src" | awk '{print $5}')" = "$expected" ] || exit 43
}
same_size
while [ "$block" -lt "$4" ]; do
    idle
    dd if="$src" bs=65536 skip="$block" count=8 2>/dev/null || exit 43
    block=$((block + 8))
done
idle
same_size
exit 0
'@
}
function Start-VideoStream($name, [long]$size, [long]$block, $mode) {
    if ($name -cnotmatch '\Ahdz_[0-9]+\.ts\z' -or $size -le 0 -or $block -lt 0) { throw 'Unexpected DVR file' }
    $blocks = [long][Math]::Ceiling($size / 65536.0)
    $i = New-Object Diagnostics.ProcessStartInfo
    $i.FileName = 'ssh'
    if ($mode -cne 'guard') { throw 'Unknown copy mode' }
    $i.Arguments = "-T $Opt root@$($script:Ip) ""sh -s -- $name $size $block $blocks $mode"""
    $i.UseShellExecute = $false; $i.RedirectStandardOutput = $true; $i.RedirectStandardInput = $true; $i.CreateNoWindow = $true
    return [Diagnostics.Process]::Start($i)
}
function Get-Rest($name, [long]$size, $part, $mode = 'guard') {
    # Read one overlapping block on resume, checking the join before appending.
    $out = [IO.File]::Open($part, 'OpenOrCreate', 'ReadWrite', 'Read')
    $q = $null
    try {
        $have = $out.Length
        if ($have -gt $size) { return 43 }
        $block = [long][Math]::Floor([Math]::Max([long]0, $have - 1) / 65536.0)
        $out.Position = $block * 65536
        $prefix = New-Object byte[] ([int]($have - $out.Position))
        if ($out.Read($prefix, 0, $prefix.Length) -ne $prefix.Length) { return 43 }
        $matched = 0
        $q = Start-VideoStream $name $size $block $mode
        $program = [Text.Encoding]::ASCII.GetBytes((Get-TransferScript).Replace("`r", '') + "`n")
        $q.StandardInput.BaseStream.Write($program, 0, $program.Length)
        $q.StandardInput.Close()
        $in = $q.StandardOutput.BaseStream
        $buf = New-Object byte[] 262144
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $marks = New-Object 'Collections.Generic.Queue[object]'   # the last few seconds, for a speed that means something
        $marks.Enqueue(@([double]0, $have))
        $frame = 0; $drawn = -1.0; $quiet = $clock.Elapsed.TotalSeconds; $n = $have
        $task = $in.ReadAsync($buf, 0, $buf.Length)
        while ($true) {
            $got = -1
            if ($task.Wait(60)) {
                $got = $task.Result
                if ($got -gt 0) {
                    $skip = [Math]::Min($got, $prefix.Length - $matched)
                    if ($skip -gt 0) {
                        if ([Convert]::ToBase64String($prefix, $matched, $skip) -cne [Convert]::ToBase64String($buf, 0, $skip)) { return 43 }
                        $matched += $skip
                    }
                    if ($n + $got - $skip -gt $size) { return 43 }
                    $out.Write($buf, $skip, $got - $skip); $n += $got - $skip
                    $quiet = $clock.Elapsed.TotalSeconds; $task = $in.ReadAsync($buf, 0, $buf.Length)
                }
            }
            $sec = $clock.Elapsed.TotalSeconds
            if ($sec - $quiet -gt 30) { return 42 }
            if ($got -eq 0 -or $sec - $drawn -ge 0.12) {
                $drawn = $sec
                if ($sec - $marks.Peek()[0] -ge 0 -and @($marks)[-1][0] -le $sec - 0.5) { $marks.Enqueue(@($sec, $n)) }
                while ($marks.Count -gt 2 -and $sec - $marks.Peek()[0] -gt 6) { $null = $marks.Dequeue() }
                $first = $marks.Peek()
                $rate = if ($sec - $first[0] -gt 0.4) { ($n - $first[1]) / 1MB / ($sec - $first[0]) } else { 0 }
                $left = if ($sec - $quiet -gt 3) { 'waiting for the goggles' } elseif ($rate -le 0.02) { '' } else {
                    $todo = ($size - $n) / 1MB / $rate
                    if ($todo -ge 60) { "{0}:{1:00} left" -f [Math]::Floor($todo / 60), [Math]::Floor($todo % 60) } else { "{0:n0} s left" -f $todo }
                }
                Mx-Live ($n / $size) ("{0:n0} of {1:n0} MB  {2:n1} MB/s  {3}" -f [Math]::Floor($n / 1MB), ($size / 1MB), $rate, $left) ($frame++)
            }
            if ($got -eq 0) { break }
        }
        if (-not $q.WaitForExit(10000)) { return 42 }
        if ($q.ExitCode -ne 0) { return $q.ExitCode }
        if ($matched -ne $prefix.Length -or $n -ne $size) { return 43 }
        return 0
    } catch { Note "copying: $($_.Exception.Message)"; return 42 } finally {
        $out.Close()
        if ($q) {
            try { if (-not $q.HasExited) { $q.Kill() } } catch { }
            $q.Dispose()
        }
        Write-Host ''
    }
}
function Do-Both {   # one key: the logs, then the video
    if (-not (Need-Goggles)) { return }
    Do-Logs
    Do-Video
}
function Do-Video {
    if (-not (Need-Goggles)) { return }
    $s = Get-State $false
    $v = $null; $all = @()
    for ($i = 0; $i -lt 5 -and -not $v; $i++) {
        $all = @(Ssh-Out 'sh -s' (Join-Path $Tool 'video.sh') | ForEach-Object { $_ } | Where-Object { $_ -like 'VIDEO *' })
        $v = $all | Select-Object -Last 1
        if (-not $v -and -not (Connect-Goggles 90 $true)) { break }
    }
    if (-not $v) { Say 'RESULT: THE CONNECTION DROPPED. Try again.' 'Red'; return }
    if ($v -eq 'VIDEO recording') { Say 'RESULT: STILL RECORDING. Unplug the quad, wait 5 seconds and try again.' 'Yellow'; return }
    if ($v -eq 'VIDEO none') {
        if ($s -and -not (Card-Ok $s)) { return }
        Say "RESULT: THERE IS NO RECORDING on the goggles' card. The connection is fine." 'Yellow'; return
    }
    if (@($all | Where-Object { $_ -cnotmatch '\AVIDEO hdz_[0-9]+\.ts [1-9][0-9]{0,17}\z' }).Count) {
        Say 'RESULT: UNRECOGNISED DVR LIST. No video copied.' 'Yellow'; return
    }
    [array]::Reverse($all)   # the newest first, then the others of the same session that aren't here yet
    $new = @($all | Where-Object { $p = $_ -split ' '; $t = Join-Path $Down $p[1]; -not ((Test-Path $t) -and (Get-Item $t).Length -eq [long]$p[2]) })
    if (-not $new.Count) { Say "RESULT: YOU ALREADY HAVE ALL OF IT. It's in $Down" 'Green'; return }
    if ($new.Count -gt 1) { Say "$($new.Count) recordings from this session to copy." }
    $mode = 'guard'
    if (-not $s -or -not $s.Game -or $s.Running -ne '12.1') { Say 'Guarded copies need 12.1 running. No video copied.' 'Yellow'; return }
    foreach ($x in $new) {
        $p = $x -split ' '
        if (-not (Get-One $p[1] ([long]$p[2]) $mode)) { return }
    }
    if ($new.Count -gt 1) { Say "RESULT: GOT ALL $($new.Count) RECORDINGS. They're in $Down" 'Green' }
}
function Get-One($name, [long]$size, $mode = 'guard') {   # False stops the whole batch, including a pause for flight.
    if ($name -cnotmatch '\Ahdz_[0-9]+\.ts\z' -or $size -le 0) { return $false }
    $to = Join-Path $Down $name
    if (Test-Path $to) {
        $to = Join-Path $Down ($name -replace '\.ts$', ("_{0:MMdd_HHmm}.ts" -f (Get-Date)))   # another recording by the same name: keep both
    }
    $part = Join-Path $Down "$name.$size.part"
    Say ("Copying {0}, {1:n0} MB. If the connection drops it carries on where it was." -f $name, ($size / 1MB))
    $stuck = 0
    while ($true) {
        $have = if (Test-Path $part) { (Get-Item $part).Length } else { 0 }
        $status = Get-Rest $name $size $part $mode
        $now = if (Test-Path $part) { (Get-Item $part).Length } else { 0 }
        if ($status -eq 0 -and $now -eq $size) { break }
        if ($status -eq 41) {
            Say 'RESULT: COPY PAUSED. Recording or armed. The partial file is safe. After landing and powering down the quad, use 2 or 3 to resume.' 'Yellow'; return $false
        }
        if ($status -eq 43) {
            Say 'RESULT: COPY STOPPED. File size, data or resume point changed. Kept the partial file for inspection.' 'Red'; return $false
        }
        if ($status -ne 255) {
            Say 'RESULT: COPY PAUSED. Could not verify recorder and flight status. Partial file kept. Try again when the quad is off.' 'Yellow'; return $false
        }
        if ($now -gt $have) { $stuck = 0 } else { $stuck++ }
        if ($now -gt $size) { throw 'Partial larger than expected.' }
        if ($now -le $size) {
            Note "video stopped at $now of $size"
            if ($stuck -ge 6 -or -not (Connect-Goggles 180 $true)) { Say "RESULT: THE CONNECTION KEPT DROPPING. What's here so far is kept: do it again and it carries on." 'Red'; return $false }
            Mx-Line 'The connection dropped. Carrying on...' 'Yellow'
        }
    }
    if ((Get-Item $part).Length -ne $size) { Say 'RESULT: COPY SIZE MISMATCH. Partial file kept.' 'Red'; return $false }
    Move-Item -LiteralPath $part -Destination $to -ErrorAction Stop
    Say "RESULT: GOT $(Split-Path $to -Leaf). It's in $Down" 'Green'
    return $true
}
function Local-Pair($version) {
    $folder = switch ($version) {
        '12.1' { Join-Path $Down 'release' }
        '11.6' { Join-Path $Library 'build91' }
        default { throw 'Unknown build' }
    }
    $manifest = @(Get-Content -LiteralPath (Join-Path $Tool "pair-$version.txt"))
    $pair = @{}
    foreach ($leaf in 'HDZGOGGLE','record') {
        $f = Join-Path $folder "$leaf.new"
        $sha = (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash
        if ($manifest -notcontains "$sha  $leaf.new") { throw "Local checksum mismatch for $leaf" }
        $pair[$leaf] = $f
        $pair["$leaf.md5"] = Md5 $f
    }
    return $pair
}
function Do-Install($version) {
    $pair = Local-Pair $version
    $valid = @('11.6','12.1' | ForEach-Object { Local-Pair $_ })
    if (-not (Need-Goggles)) { return }
    $s = Get-State $true
    if (-not $s -or -not (Card-Ok $s)) { return }
    if ($s.Platform -ne 'HDZGOGGLE2' -or -not $s.Game -or $s.Free -lt 48) { throw 'Requires a running fr0gOS Goggle 2 SD install and 48 MiB free.' }
    $matchesPair = @($valid | Where-Object { $_['HDZGOGGLE.md5'] -eq $s.Md5.HDZGOGGLE -and $_['record.md5'] -eq $s.Md5.record })
    if (-not $matchesPair.Count) { throw 'Unrecognised or mixed pair. No update made.' }
    if ($s.Md5.HDZGOGGLE -eq $pair['HDZGOGGLE.md5'] -and $s.Md5.record -eq $pair['record.md5']) {
        Say 'This pair is already on the SD card. Power cycle if needed and verify the running version.'; return
    }
    $id = Get-Random -Minimum 100000 -Maximum 999999
    $dst = "/mnt/extsd/AR/lab-$id"
    $argsLine = "$id $version $($pair['HDZGOGGLE.md5']) $($pair['record.md5'])"
    $inst = Join-Path $Tool 'install.sh'
    $check = Ssh-Out "sh -s -- $argsLine check" $inst
    if ($check -notcontains 'RESULT: OK idle') { throw "Preflight stopped. $($check -join ' ')" }
    $made = Ssh-Out "mkdir $dst && echo READY"
    if ($made -notcontains 'READY') { throw 'Could not prepare a new staging folder.' }
    foreach ($item in @(@($inst,'go'),@($pair.HDZGOGGLE,'app'),@($pair.record,'rec'))) {
        $c = Run-Live "scp -q -O $Opt ""$($item[0])"" root@$($script:Ip):$dst/$($item[1]) < $Null0" "Staging $($item[1])"
        if ($c -ne 0) { throw 'Staging interrupted. Existing pair left in place.' }
    }
    $sum = Ssh-Out "md5sum $dst/go"
    if (($sum -join ' ') -notmatch ("^" + (Md5 $inst) + "\s")) { throw 'Updater checksum mismatch.' }
    $go = "cd $dst || exit 1; (trap '' HUP; sh go $argsLine install > result 2>&1 < /dev/null &); echo STARTED"
    $null = Ssh-Out $go
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt 180) {
        Start-Sleep -Seconds 2
        $l = Ssh-Out "cat $dst/result"
        $r = @($l | Where-Object { $_ -like 'RESULT:*' })
        if ($l -contains "RUN $id" -and $r.Count) {
            if ($r[-1] -notlike 'RESULT: OK*') { throw $r[-1] }
            Say $r[-1] 'Green'
            Say 'Power the goggles fully off and on. Leave the quad off.' 'Yellow'
            Wait-Restart $version $s.Boot
            return
        }
    }
    throw "Status unknown. Check $dst/result and AR/before-lab-$id on the SD card before restarting."
}
function Invoke-Lab($action) {
    switch ($action) {
        'check' {
            foreach ($v in '12.1','11.6') { $null = Local-Pair $v; Write-Host "PASS $v local pair" }
        }
        '1' { Do-Install '12.1' }
        '2' { Do-Video }
        '3' { Do-Both }
        '4' { if (Need-Goggles) { Do-Logs } }
        '5' { Do-Install '11.6' }
        default { throw 'Unknown selection.' }
    }
}
if ($Do) { Invoke-Lab $Do; return }
while ($true) {
    Write-Host ''
    Write-Host '   fr0gOS    /    12.1   +   GOGGLE 2    /    RACE BENCH' -ForegroundColor Green
    Write-Host '   Keep quads powered off for updates and file transfers.' -ForegroundColor Yellow
    Write-Host '   1   Install 12.1 SD pair       4   Collect logs'
    Write-Host '   2   Resume video              5   Return to 11.6'
    Write-Host '   3   Logs and video'
    Write-Host '   Q   Quit                      check   Local checks only'
    $choice = Read-Host '   Select'
    if ($choice -eq 'Q') { break }
    try { Invoke-Lab $choice } catch { Say $_.Exception.Message 'Red' }
}
