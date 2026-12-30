# fr0gOS: talks to the goggles over Wi-Fi. Waits for them, finds them, retries. Started by GOGGLES.bat
param([string]$Do = '')
$ErrorActionPreference = 'Stop'
$Tool = $PSScriptRoot
$Down = Split-Path $Tool -Parent
$Res = Join-Path $Down 'AR_results'
$Win = $env:OS -eq 'Windows_NT'
$HomeDir = if ($Win) { $env:USERPROFILE } else { $env:HOME }
$Key = Join-Path (Join-Path $HomeDir '.ssh') 'goggles_key'
$Null0 = if ($Win) { 'nul' } else { '/dev/null' }
$IpFile = Join-Path $Tool 'goggles_ip.txt'
$Log = Join-Path $Res 'goggles_tool.txt'
$Opt = "-i ""$Key"" -o HostKeyAlgorithms=+ssh-rsa -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=8 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 -o HostKeyAlias=fr0g-goggles -o StrictHostKeyChecking=accept-new -o LogLevel=ERROR"
# The green look. Without it the tool works just the same, in plain text
try { . (Join-Path $PSScriptRoot 'matrix.ps1') } catch {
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
function Nets {   # the home networks this PC is on
    $p = @()
    foreach ($n in [Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
        if ($n.OperationalStatus -ne 'Up') { continue }
        foreach ($a in $n.GetIPProperties().UnicastAddresses) {
            $s = $a.Address.ToString()
            if ($s -match '^(192\.168\.\d+|10\.\d+\.\d+|172\.(1[6-9]|2\d|3[01])\.\d+)\.\d+$') { $p += $Matches[1] }
        }
    }
    return @($p | Select-Object -Unique -First 4)
}
function Is-Goggles($ip) {
    $s = Ssh-Out 'sh -s' (Join-Path $Tool 'state.sh') $ip
    return ($s -contains 'GOGGLES')
}
function Connect-Goggles($wait = 240, $quiet = $false) {
    $known = @()
    if ($script:Ip) { $known += $script:Ip }
    if (Test-Path $IpFile) { $known += (Get-Content $IpFile -TotalCount 1).Trim() }
    if ($env:FR0G_IP) { $known += $env:FR0G_IP }   # nothing known: everyone in the house gets asked
    $known = @($known | Where-Object { $_ } | Select-Object -Unique)
    $t0 = Get-Date; $told = $false; $hint = $false; $swept = $t0
    while ($true) {
        $s = [int]((Get-Date) - $t0).TotalSeconds
        $try = @(Open-Port $known 2500)
        if (-not $try.Count -and $s -ge 12 -and ((Get-Date) - $swept).TotalSeconds -ge 12) {   # not where they were: ask everyone in the house
            $all = foreach ($n in Nets) { 1..254 | ForEach-Object { "$n.$_" } }
            if ($all) { $try = @(Open-Port $all 3000) }
            $swept = Get-Date
        }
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
# The player's own DOOM2.WAD, or else DOOM.WAD: next to this tool, or wherever Steam or GOG put the game. Only ever read
function Find-Doom {
    $spots = @((Split-Path $Tool -Parent))
    $libs = @()
    foreach ($k in 'HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam') {
        try { $v = Get-ItemProperty $k -ErrorAction Stop; foreach ($x in $v.SteamPath, $v.InstallPath) { if ($x) { $libs += ($x -replace '/', '\') } } } catch { }
    }
    foreach ($l in @($libs | Select-Object -Unique)) {
        $vdf = Join-Path $l 'steamapps\libraryfolders.vdf'
        if (Test-Path $vdf) { foreach ($m in [regex]::Matches([IO.File]::ReadAllText($vdf), '"path"\s+"([^"]+)"')) { $libs += $m.Groups[1].Value.Replace('\\', '\') } }
    }
    foreach ($l in @($libs | Select-Object -Unique)) {
        $c = Join-Path $l 'steamapps\common'
        if (Test-Path $c) { $spots += @(Get-ChildItem -LiteralPath $c -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'doom' } | ForEach-Object { $_.FullName }) }
    }
    foreach ($r in 'C:\GOG Games', 'D:\GOG Games', 'C:\Program Files (x86)\GOG Galaxy\Games', 'D:\GAMES', 'C:\Games', 'C:\DOOM', 'D:\DOOM', 'C:\DOOM2', 'D:\DOOM2', 'C:\XboxGames', 'D:\XboxGames') {
        if (Test-Path $r) { $spots += @(Get-ChildItem -LiteralPath $r -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'doom' } | ForEach-Object { $_.FullName }); if ($r -match 'DOOM2?$') { $spots += $r } }
    }
    foreach ($name in 'DOOM2.WAD', 'DOOM.WAD') {
        foreach ($d in $spots) {
            $all = @(Get-ChildItem -LiteralPath $d -Filter $name -File -ErrorAction SilentlyContinue)
            if ($d -ne $spots[0]) { $all += @(Get-ChildItem -LiteralPath $d -Filter $name -File -Recurse -ErrorAction SilentlyContinue) }
            foreach ($f in $all) {
                if ($f.Length -lt 10MB -or $f.Length -gt 40MB) { continue }
                $b = New-Object byte[] 4; $h = [IO.File]::OpenRead($f.FullName); $null = $h.Read($b, 0, 4); $h.Close()
                if ([Text.Encoding]::ASCII.GetString($b) -eq 'IWAD' -and -not [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($f.FullName)).Contains('FREEDOOM')) { return $f }   # Freedoom goes by the same name sometimes
            }
        }
    }
}
function Do-Install($folder, $ver) {
    $dir = Join-Path (Join-Path $Down 'AR_card_fix') $folder
    $names = 'HDZGOGGLE', 'record', 'art', 'sounds', 'faces'
    if ($ver -notin '11.5','11.4','11.3','11.2','11.1','11.0','10.9','10.8','10.7','10.6','10.5','10.4','10.3','10.2','10.1','10.0','9.9.1','9.9','9.8.3','9.8.1','9.8','9.7','9.6','9.5','9.4','9.2') { throw 'Unsupported version' }
    $sky = $ver -in '11.5','11.4','11.3','11.2','11.1','11.0','10.9','10.8','10.7','10.6','10.5','10.4','10.3','10.2','10.1','10.0','9.9.1','9.9','9.8.3','9.8.1','9.8','9.7','9.6','9.5','9.4'
    if ($sky -and $ver -notin '11.5','11.4','11.3','11.2','11.1','11.0','10.9','10.8','10.7','10.6','10.5','10.4','10.3','10.2') { $names += 'voxels' }
    $want = @{}
    foreach ($n in $names) {
        $f = Join-Path $dir "$n.new"
        if (-not (Test-Path $f)) { Say "RESULT: $f is missing on this PC. Check the installer log." 'Red'; return }
        $want[$n] = Md5 $f
    }
    $inst = Join-Path $Tool 'install.sh'; $instMd5 = Md5 $inst
    $wal = if ($sky) { Join-Path $dir 'walls.txt' } else { Join-Path $Tool 'walls.txt' }
    $walMd5 = Md5 $wal
    if ($sky) {
        $hashes = @(Get-Content -LiteralPath (Join-Path $dir 'SHA256SUMS.txt'))
        foreach ($leaf in (@($names | ForEach-Object { "$_.new" }) + 'walls.txt')) {
            $hash = (Get-FileHash -LiteralPath (Join-Path $dir $leaf) -Algorithm SHA256).Hash
            if ($hashes -notcontains "$hash  $leaf") { throw "Local checksum failed for $leaf" }
        }
    }
    $wads = @()
    $wad = Join-Path $dir 'DOOM1.WAD'
    if (Test-Path $wad) { $wads += , @($wad, 'DOOM1.WAD', (Md5 $wad)) }
    if ($ver -in '11.5','11.4','11.3','11.2','11.1','11.0','10.9','10.8','10.7','10.6','10.5','10.4','10.3','10.2','10.1','10.0') {
        Say 'Looking for your own copy of Doom on this PC...'
        $own = @(Find-Doom)
        foreach ($f in $own) { Say "Found $($f.FullName)" 'Green'; $wads += , @($f.FullName, $f.Name.ToUpper(), (Md5 $f.FullName)) }
        if (-not $own.Count) { Say 'No DOOM2.WAD here, so this is the shareware Doom. Install DOOM + DOOM II from Steam, or put DOOM2.WAD in D:\Downloads, and run this again for all of it.' 'Yellow' }
    }
    if (-not (Need-Goggles)) { return }
    $done = $false
    for ($round = 0; $round -lt 12 -and -not $done; $round++) {
        $s = Get-State $true
        if (-not $s) { continue }
        if (-not (Card-Ok $s)) { return }
        if ($s.Platform -ne 'HDZGOGGLE2') {
            Say "RESULT: Cannot verify Goggle 2. Model '$($s.Platform)', stock '$($s.Stock)'. No files sent." 'Red'
            return
        }
        if (-not $round) { Say "Verified Goggle 2. Stock $($s.Stock). Card has $($s.Free) MiB free." }
        if ($s.Free -lt 48) { throw 'Free at least 48 MiB on the SD card first.' }
        $todo = @()
        foreach ($n in $names) { if ($s.Md5[$n] -ne $want[$n] -and $s.Md5["$n.new"] -ne $want[$n]) { $todo += , @((Join-Path $dir "$n.new"), "$n.new") } }
        if ($s.Md5['install.sh'] -ne $instMd5) { $todo += , @($inst, 'install.sh') }
        if ($s.Md5['walls.txt'] -ne $walMd5) { $todo += , @($wal, 'walls.txt') }
        foreach ($w in $wads) { if ($s.Md5[$w[1]] -ne $w[2]) { $todo += , @($w[0], $w[1]) } }
        if (-not $todo.Count) { $done = $true; break }
        if ($round) { Say "Sending again what didn't arrive whole ($($todo.Count) to go)..." 'Yellow' }
        foreach ($t in $todo) {
            Say ("Sending {0} ({1:n1} MB)..." -f $t[1], ((Get-Item $t[0]).Length / 1MB))
            $c = Run-Live "scp -q -O $Opt ""$($t[0])"" root@$($script:Ip):/mnt/extsd/AR/$($t[1]) < $Null0" ("sending {0}" -f $t[1])
            if ($c -ne 0) { Note "scp $($t[1]) failed, $c"; if (-not (Connect-Goggles 120 $true)) { break } }
        }
    }
    if (-not $done) { Say "RESULT: THE CONNECTION KEPT DROPPING. The goggles still have their old build. Move closer to the router and try again." 'Red'; return }
    Say 'Everything arrived whole. Installing...'
    $id = Get-Random -Minimum 100000 -Maximum 999999
    $go = "cd /mnt/extsd/AR || exit 1; (trap '' HUP; sh install.sh $id 48 $ver $($want['HDZGOGGLE']) $($want['record']) $($want['art']) $($want['sounds']) $($want['faces']) $walMd5 $($want['voxels']) > install.txt 2>&1 < /dev/null &); echo STARTED"
    $null = Ssh-Out $go
    $t0 = Get-Date; $started = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt 240) {   # it runs on by itself on the goggles, connection or not: ask how it went
        Start-Sleep -Seconds 2
        $l = Ssh-Out 'cat /mnt/extsd/AR/install.txt'
        $mine = $l -contains "RUN $id"
        $r = @($l | Where-Object { $_ -like 'RESULT:*' })
        if ($mine -and $r.Count) {
            if ($r[-1] -like 'RESULT: OK*') {
                Say ''; Say '************************************************************' 'Green'
                Say "  RESULT: $ver IS ON THE CARD." 'Green'
                Say "  $($r[-1])"
                Say '  NOW TURN THE GOGGLES FULLY OFF AND ON AGAIN.' 'Green'
                Say '************************************************************' 'Green'
                Wait-Restart $ver $s.Boot
            } else { Say $r[-1] 'Red'; Say 'Check the SD card and installer log.' 'Red' }
            return
        }
        if (-not $mine) {
            if (-not $l.Count) { $null = Connect-Goggles 90 $true }
            if (((Get-Date) - $started).TotalSeconds -gt 15) { $null = Ssh-Out $go; $started = Get-Date }
        }
    }
    Say "RESULT: LOST SIGHT OF IT while installing. Run it again, that's safe." 'Red'
}
function Do-Logs($quiet = $false) {
    $o = Join-Path $Res 'logs.txt'
    for ($i = 0; $i -lt 5; $i++) {
        $l = Ssh-Out 'sh -s' (Join-Path $Tool 'logs.sh')
        if ($l -contains 'END OF LOGS') { Set-Content $o $l; if (-not $quiet) { Say 'RESULT: GOT THE LOGS. Tell Claude "done".' 'Green' }; return }
        if (-not (Connect-Goggles 90 $true)) { break }
    }
    if (-not $quiet) { Say 'RESULT: THE LOGS DID NOT COME THROUGH. Try again.' 'Red' }
}
function Get-Rest($name, [long]$size, $part) {   # the rest of a file on the goggles, onto the end of what is here. Every byte is counted as it comes in: asking Windows how big a file is while it grows gives old answers
    $have = if (Test-Path $part) { (Get-Item $part).Length } else { [long]0 }
    $i = New-Object Diagnostics.ProcessStartInfo
    $i.FileName = 'ssh'
    $i.Arguments = "-n $Opt root@$($script:Ip) ""tail -c +$($have + 1) /mnt/extsd/DCIM/100HDZRO/$name"""
    $i.UseShellExecute = $false; $i.RedirectStandardOutput = $true; $i.CreateNoWindow = $true
    $q = [Diagnostics.Process]::Start($i)
    $out = [IO.File]::Open($part, 'Append', 'Write', 'Read')
    try {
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
                if ($got -gt 0) { $out.Write($buf, 0, $got); $n += $got; $quiet = $clock.Elapsed.TotalSeconds; $task = $in.ReadAsync($buf, 0, $buf.Length) }
            }
            $sec = $clock.Elapsed.TotalSeconds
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
    } catch { Note "copying: $($_.Exception.Message)" } finally {
        $out.Close()
        try { if (-not $q.HasExited) { $q.Kill() } } catch { }
    }
    Write-Host ''
}
function Do-Both {   # one key: the logs, then the video
    if (-not (Need-Goggles)) { return }
    Do-Logs
    $script:HaveLogs = $true
    try { Do-Video } finally { $script:HaveLogs = $false }
}
function Do-Video {
    if (-not (Need-Goggles)) { return }
    $s = Get-State $false
    if (-not $script:HaveLogs) { Do-Logs $true }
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
    [array]::Reverse($all)   # the newest first, then the others of the same session that aren't here yet
    $new = @($all | Where-Object { $p = $_ -split ' '; $t = Join-Path $Down $p[1]; -not ((Test-Path $t) -and (Get-Item $t).Length -eq [long]$p[2]) })
    if (-not $new.Count) { Say "RESULT: YOU ALREADY HAVE ALL OF IT. It's in $Down" 'Green'; return }
    if ($new.Count -gt 1) { Say "$($new.Count) recordings from this session to copy." }
    foreach ($x in $new) {
        $p = $x -split ' '
        if (-not (Get-One $p[1] ([long]$p[2]))) { return }
    }
    if ($new.Count -gt 1) { Say "RESULT: GOT ALL $($new.Count) RECORDINGS. They're in $Down" 'Green' }
}
function Get-One($name, [long]$size) {   # one recording. False: the connection is gone for good
    $to = Join-Path $Down $name
    if (Test-Path $to) {
        $to = Join-Path $Down ($name -replace '\.ts$', ("_{0:MMdd_HHmm}.ts" -f (Get-Date)))   # another recording by the same name: keep both
    }
    $part = Join-Path $Down "$name.$size.part"
    Say ("Copying {0}, {1:n0} MB. If the connection drops it carries on where it was." -f $name, ($size / 1MB))
    $stuck = 0
    while ($true) {
        $have = if (Test-Path $part) { (Get-Item $part).Length } else { 0 }
        if ($have -ge $size) { break }
        Get-Rest $name $size $part
        $now = if (Test-Path $part) { (Get-Item $part).Length } else { 0 }
        if ($now -gt $have) { $stuck = 0 } else { $stuck++ }
        if ($now -lt $size) {
            Note "video stopped at $now of $size"
            if ($stuck -ge 6 -or -not (Connect-Goggles 180 $true)) { Say "RESULT: THE CONNECTION KEPT DROPPING. What's here so far is kept: do it again and it carries on." 'Red'; return $false }
            Mx-Line 'The connection dropped. Carrying on...' 'Yellow'
        }
    }
    if ((Get-Item $part).Length -ne $size) { Remove-Item $part; Say 'RESULT: THE COPY CAME OUT WRONG and was thrown away. Try again.' 'Red'; return $false }
    Move-Item $part $to
    Say "RESULT: GOT $(Split-Path $to -Leaf). It's in $Down" 'Green'
    return $true
}
function Do-Delete {
    if (-not (Need-Goggles)) { return }
    $s = Get-State $false
    if (-not $s) { Say 'RESULT: THE CONNECTION DROPPED. Nothing deleted.' 'Red'; return }
    if (-not (Card-Ok $s)) { return }
    $l = @(Ssh-Out 'sh -s list; echo LIST END' (Join-Path $Tool 'footage.sh') | ForEach-Object { $_ })
    if ($l -notcontains 'LIST END') { Say 'RESULT: THE CONNECTION DROPPED. Nothing deleted.' 'Red'; return }
    $v = @($l | Where-Object { $_ -match '^hdz_\d+\.(ts|mp4)$' })
    if (-not $v.Count) { Say "RESULT: THERE IS NO FOOTAGE on the goggles' card." 'Yellow'; return }
    $not = @($v | Where-Object { -not (Test-Path (Join-Path $Down $_)) })
    Set-Content (Join-Path $Res 'footage_not_on_pc.txt') $not
    Say ''; Say "$($v.Count) recordings are on the goggles' card. $($not.Count) are NOT in $Down under the same name:" 'Yellow'
    Say (($not | Select-Object -First 30) -join '  ')
    Say 'Deleting is FOREVER. Only DVR footage goes; the game and settings stay.' 'Yellow'
    $a = Mx-Ask 'Type DELETE to wipe it all, or just press Enter to keep it'
    if ($a -cne 'DELETE') { Say 'RESULT: NOTHING DELETED.' 'Green'; return }
    Say (((Ssh-Out 'sh -s wipe' (Join-Path $Tool 'footage.sh')) | Where-Object { $_ -like 'RESULT*' }) -join ' ') 'Green'
}
function Do-Icon {   # Windows won't pin a .bat, but it will pin a shortcut to cmd.exe that runs one
    $lnk = Join-Path $Down 'Goggles.lnk'
    $s = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk)
    $s.TargetPath = Join-Path $env:SystemRoot 'System32\cmd.exe'
    $s.Arguments = '/c ""' + (Join-Path $Down 'GOGGLES.bat') + '""'
    $s.WorkingDirectory = $Down
    $s.IconLocation = (Join-Path $Tool 'frog.ico') + ',0'
    $s.Description = 'fr0gOS goggles'
    $s.Save()
    Say 'RESULT: MADE THE ICON. A folder opens with "Goggles" (the frog) picked out.' 'Green'
    Say 'Right-click it, Show more options, Pin to taskbar.' 'Green'
    Start-Process explorer.exe ('/select,"' + $lnk + '"')
}
function Do-Hdmi {   # beeps out of the HDMI socket: is the sound wire where it ought to be? Nothing stays changed
    Say 'Plug the goggles into the monitor with HDMI, turn the monitor''s sound UP, and check you can see the goggles'' picture on it.' 'Yellow'
    $null = Mx-Ask 'Ready? Press Enter'
    if (-not (Need-Goggles)) { return }
    $dir = Join-Path $Tool 'hdmi'
    foreach ($f in 'hdmi_test.sh', 'beep1.raw', 'beep2.raw') {
        $c = 1
        for ($i = 0; $i -lt 4 -and $c; $i++) {
            $c = Run-Live "scp -q -O $Opt ""$(Join-Path $dir $f)"" root@$($script:Ip):/tmp/$f < $Null0" "sending $f"
            if ($c -and -not (Connect-Goggles 60 $true)) { break }
        }
        if ($c) { Say 'RESULT: COULD NOT SEND THE TEST. Nothing was changed. Try again closer to the router.' 'Red'; return }
    }
    $id = Get-Random -Minimum 100000 -Maximum 999999
    Say 'LISTEN TO THE MONITOR NOW. First single beeps for 9 seconds, then double beeps. Leave the goggles'' buttons alone.' 'Green'
    $null = Ssh-Out "echo RUN $id > /tmp/hdmi_test.txt; (sh /tmp/hdmi_test.sh >> /tmp/hdmi_test.txt 2>&1 < /dev/null &); echo ok"
    $t0 = Get-Date; $l = @(); $slow = $false
    while (((Get-Date) - $t0).TotalSeconds -lt 200) {
        Start-Sleep -Seconds 2
        $m = Ssh-Out 'cat /tmp/hdmi_test.txt'
        if ($m -contains "RUN $id") { $l = $m }   # if they drop out, keep what there was
        if (-not $slow -and $l -match '^WAITING') { $slow = $true; Say 'THE HDMI OUTPUT IS OFF. Go to the goggles'' menu, or pick HDZero or analog as the source (not HDMI in), until their picture shows on the monitor. Still waiting...' 'Yellow' }
        if ($l -contains "RUN $id" -and @($l | Where-Object { $_ -like 'PUT BACK*' }).Count) { break }
    }
    $out = Join-Path $Res 'hdmi_sound.txt'
    Add-Content $out ("---- {0:yyyy-MM-dd HH:mm:ss}" -f (Get-Date)); Add-Content $out $l
    $r = @($l | Where-Object { $_ -like 'RESULT:*' })
    if (-not $r.Count) { Say 'RESULT: LOST THE GOGGLES during the test. Turn them off and on: that puts everything back. Then try again.' 'Red'; return }
    if ($r[-1] -like 'RESULT: NO*') { Say "$($r[-1])" 'Yellow'; Say 'Tell Claude "done".' 'Yellow'; return }
    Mx-Item 1 'Only the single beeps'
    Mx-Item 2 'Only the double beeps'
    Mx-Item 3 'Both'
    Mx-Item 0 'Nothing'
    $h = (Mx-Ask 'What came out of the MONITOR? Type a number').Trim()
    Add-Content $out "HEARD $h"; Note "hdmi heard $h"
    if ($h -match '^[123]$') { Say 'RESULT: HDMI SOUND WORKS. Tell Claude "done" and it goes into the game.' 'Green' } else { Say 'RESULT: No sound yet, but the report says why. Tell Claude "done".' 'Yellow' }
}
function Do-Jobs {   # he leaves this open; tests that Claude puts in goggles\jobs run on the goggles, one at a time, and what they print goes to AR_results\jobs
    $in = Join-Path $Tool 'jobs'; $old = Join-Path $in 'done'; $res = Join-Path $Res 'jobs'
    foreach ($d in $in, $old, $res) { if (-not (Test-Path $d)) { New-Item -ItemType Directory $d | Out-Null } }
    Say 'HANDS FREE. Leave this window open and the goggles on. I''ll say here when to listen or turn them off and on. Close the window to stop.' 'Green'
    $last = Get-Date; $beat = Join-Path $res 'window_open.txt'
    while (((Get-Date) - $last).TotalHours -lt 3) {
        Set-Content $beat ("{0:yyyy-MM-dd HH:mm:ss}" -f (Get-Date))
        $job = Get-ChildItem -LiteralPath $in -Filter 'job_*.sh' -File | Sort-Object Name | Select-Object -First 1
        if (-not $job) { Start-Sleep -Seconds 2; continue }
        $last = Get-Date; $name = $job.BaseName; $out = Join-Path $res "$name.txt"
        $text = [IO.File]::ReadAllText($job.FullName)
        $what = if ($text -match '(?m)^# what: (.+)$') { $Matches[1].Trim() } else { $name }
        Set-Content $out ("JOB $name {0:yyyy-MM-dd HH:mm:ss}" -f (Get-Date))
        if ($text -match 'mtd_debug|/dev/mtd|flashcp|flash_erase|update_goggle|write_flashes|hdz_upgrade|burnuboot|fw_setenv|dd\s+.*of=/dev|mkfs|rm\s+-r') {
            Say "REFUSED ${name}: this window only runs tests, nothing that flashes or wipes." 'Red'
            Add-Content $out 'REFUSED'; Move-Item -LiteralPath $job.FullName (Join-Path $old $job.Name) -Force; continue
        }
        Say "NEXT TEST: $what" 'Green'
        if (-not (Connect-Goggles 600 $true)) { Say 'The goggles are not answering. Turn them on; I''ll keep trying.' 'Yellow'; continue }
        $files = @(); if ($text -match '(?m)^# files: (.+)$') { $files = @($Matches[1].Trim() -split '\s+') }
        $bad = $false
        foreach ($p in @(@{ F = $job.FullName; N = 'job.sh' }) + @($files | ForEach-Object { @{ F = (Join-Path $Tool $_); N = (Split-Path $_ -Leaf) } })) {
            $c = 1
            for ($i = 0; $i -lt 4 -and $c; $i++) { $c = Run "scp -q -O $Opt ""$($p.F)"" root@$($script:Ip):/tmp/$($p.N) < $Null0"; if ($c) { $null = Connect-Goggles 60 $true } }
            if ($c) { $bad = $true }
        }
        if ($bad) { Say 'Could not send it. Trying again in a moment.' 'Yellow'; Start-Sleep -Seconds 5; continue }
        foreach ($m in [regex]::Matches($text, '(?m)^# say: (.+)$')) { Say $m.Groups[1].Value.Trim() 'Yellow' }
        $id = Get-Random -Minimum 100000 -Maximum 999999
        $null = Ssh-Out "echo RUN $id > /tmp/job.txt; ((sh /tmp/job.sh; echo JOB END) >> /tmp/job.txt 2>&1 < /dev/null &); echo ok"
        $t0 = Get-Date; $l = @(); $seen = 0; $ended = $false
        while (((Get-Date) - $t0).TotalSeconds -lt 300) {
            Start-Sleep -Seconds 2
            Set-Content $beat ("{0:yyyy-MM-dd HH:mm:ss}" -f (Get-Date))
            $m = Ssh-Out 'cat /tmp/job.txt'
            if ($m -contains "RUN $id") {
                $l = $m
                foreach ($x in @($l | Select-Object -Skip $seen)) { if ($x -like 'TELL *') { Say $x.Substring(5) 'Yellow' } }
                $seen = $l.Count
            }
            if ($l -contains 'JOB END') { $ended = $true; break }
        }
        Add-Content $out $l
        Add-Content $out $(if ($ended) { 'FINISHED' } else { 'NO END: the goggles stopped answering or it took over 5 minutes' })
        $ask = if ($text -match '(?m)^# ask: (.+)$') { $Matches[1].Trim() } else { '' }
        if ($ask) { $a = Mx-Ask $ask; Add-Content $out "ANSWER $a" }
        Move-Item -LiteralPath $job.FullName (Join-Path $old $job.Name) -Force
        Say "Done: $what. Waiting for the next one..." 'Green'
        $last = Get-Date
    }
    Say 'Nothing for 3 hours, so I''m closing. Run it again any time.' 'Yellow'
}
function Choose($k) {
    Note "---- choice $k"
    $b = Get-Content (Join-Path $Tool 'builds.txt') | Where-Object { $_ -match '\S' } | ForEach-Object { , ($_ -split '\s+') }
    try {
        switch ($k) {
            '1' { Do-Install $b[0][1] $b[0][0] }
            '2' { Do-Both }
            '3' { Do-Video }
            '4' { if (Need-Goggles) { Do-Logs } }
            '5' { Do-Delete }
            '7' { Do-Icon }
            '8' { Do-Hdmi }
            '9' { Do-Jobs }
            '6' { Do-Install $b[1][1] $b[1][0] }
        }
    } catch { Say "RESULT: SOMETHING BROKE IN THE TOOL: $($_.Exception.Message). Check the installer log." 'Red'; Note $_.ScriptStackTrace }
}
# Claude leaves a newer tool in fr0g_SYSTEM\next_tool, with a READY file that has the checksum of each part. It is taken when nothing is going on: at the start, and between two choices
$Next = Join-Path (Join-Path $Down 'fr0g_SYSTEM') 'next_tool'
function New-Tool {
    $r = Join-Path $Next 'READY'
    if (-not (Test-Path -LiteralPath $r)) { return $false }
    try {
        $parts = @(Get-Content -LiteralPath $r | Where-Object { $_ -match '\S' } | ForEach-Object { , ($_ -split '\s+', 2) })
        foreach ($p in $parts) {
            if ($p[1] -notin 'install.sh', 'builds.txt', 'goggles.ps1') { throw "not mine: $($p[1])" }
            if ((Get-FileHash -LiteralPath (Join-Path $Next $p[1]) -Algorithm SHA256).Hash -ne $p[0]) { throw "$($p[1]) is not complete" }
        }
        foreach ($p in $parts) { Copy-Item -LiteralPath (Join-Path $Next $p[1]) -Destination (Join-Path $Tool $p[1]) -Force }
        Move-Item -LiteralPath $r -Destination (Join-Path $Next 'TAKEN') -Force
        Note 'a newer tool, taken from next_tool'
        return $true
    } catch { Note "the newer tool was left alone: $($_.Exception.Message)"; return $false }
}
function Again {   # the same window, the new tool
    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $Tool 'goggles.ps1'))
    if ($Do) { $a += @('-Do', $Do) }
    & (Get-Process -Id $PID).Path @a
    exit $LASTEXITCODE
}
if (New-Tool) { Again }
if ($Do) { Choose $Do; exit }
Frog 'hello'
Mx-Open 'GOGGLES'   # straight to the menu: he doesn't want the intro here
while ($true) {
    $b = @(Get-Content (Join-Path $Tool 'builds.txt') | Where-Object { $_ -match '\S' } | ForEach-Object { ($_ -split '\s+')[0] })
    Write-Host ''

    Mx-Banner 'GOGGLES'
    Write-Host ''
    Mx-Item 1 "Install $($b[0])"
    Mx-Item 2 'Get the logs AND the video'
    Mx-Item 3 'Only the video'
    Mx-Item 4 'Only the logs'
    Mx-Item 5 'Delete the footage on the goggles'
    Mx-Item 6 "Go back to $($b[1])"
    Mx-Item 7 'Make an icon for the taskbar'
    Mx-Item 8 'Test sound over HDMI'
    Mx-Item 9 'Hands free: Claude runs the tests'
    Mx-Item 0 'Jack out (close)'
    $k = (Mx-Ask 'Type a number and press Enter').Trim()
    if ($k -eq '0') { Frog 'bye' $true; exit }
    if (New-Tool) { Mx-Line 'There is a newer version. Pick again.' 'Yellow'; Again }
    if ($k -match '^[1-9]$') { Choose $k }
}
