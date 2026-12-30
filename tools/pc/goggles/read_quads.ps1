param([string]$Port = '')
# Reads the settings of each quad plugged in over USB and saves them. It only reads: nothing on a quad is changed.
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
$done = @()
if (-not $Port) { Mx-Start 'QUAD CHECK' @('Hello, fr0g.', 'Read only. Nothing gets changed.') }
Mx-Banner 'QUAD CHECK'
Say ''
Say 'READING YOUR QUADS. Nothing on them gets changed.' 'Green'
Say 'No battery. Close Betaflight. Unplug the radio.'
Say 'Plug in one quad.' 'Yellow'
Frog 'hello'
while ($true) {
    $p = Find-Port
    if (-not $p) { Start-Sleep -Seconds 1; continue }
    Start-Sleep -Seconds 4      # let it finish starting, so its self-check means something
    $s = $null; $ok = $false
    try {
        $s = New-Object System.IO.Ports.SerialPort $p, 115200
        $s.ReadTimeout = 300; $s.WriteTimeout = 2000; $s.ReadBufferSize = 65536
        $s.Open(); try { $s.DtrEnable = $true } catch { }
        Start-Sleep -Milliseconds 300; $s.DiscardInBuffer(); $s.Write("#`r`n"); Start-Sleep -Milliseconds 900; [void]$s.ReadExisting()
        $ver = Ask $s 'version'
        if ($ver -match 'Betaflight') {
            $text = $ver
            foreach ($c in 'status', 'tasks', 'diff all', 'dump rates', 'dump profile', 'get failsafe', 'get small_angle', 'get airmode', 'get expresslrs', 'get motor_', 'get align_board', 'get ledstrip', 'get osd_rcchannels', 'get crashflip', 'get vbat', 'get vtx', 'aux', 'adjrange', 'serial', 'dma show') {
                $text += "`r`n######## $c`r`n" + (Ask $s $c 400 25000)
            }
            $name = 'unnamed'
            if ($text -match 'set craft_name = ([^\r\n]+)') { $name = $Matches[1].Trim() }
            if ($text -match '######## diff all[\s\S]*?\nsave') { $ok = $true }
            $f = Join-Path $Out (($name -replace '[^\w.-]', '_') + '.txt')
            Set-Content $f $text
        }
        try { $s.Write("exit`r`n"); Start-Sleep -Milliseconds 300 } catch { }
    } catch { Say "  ($($_.Exception.Message))" } finally { if ($s) { try { $s.Close() } catch { } } }
    if ($ok) { $done += $name; Say "RESULT: GOT $name. Unplug it and plug in the next one." 'Green'; Say "So far: $($done -join ', '). Close this window when you've done them all."; Frog 'got' }
    else { Say 'RESULT: THAT ONE DID NOT ANSWER. Close Betaflight, unplug it and plug it back in.' 'Red'; Frog 'oops' }
    if ($Port) { break }
    $gone = 0
    while ($gone -lt 3) { Start-Sleep -Seconds 1; if (Find-Port) { $gone = 0 } else { $gone++ } }   # it restarts once by itself; wait until it's really unplugged
    Say 'Ready for the next quad.' 'Yellow'
}
