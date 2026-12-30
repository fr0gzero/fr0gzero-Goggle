# The look of every fr0gzero tool: a green terminal with code raining down. Only looks: if anything in here fails, the tool carries on in plain text.
# Kept to plain ASCII, because Windows PowerShell reads a file like this in the old code page. Anything fancier is made from its number.
$script:MxOn = $true
try { if ([Console]::IsOutputRedirected -or [Console]::WindowWidth -lt 60) { $script:MxOn = $false } } catch { $script:MxOn = $false }
$script:MxRnd = New-Object Random
$script:MxWide = [bool]$env:WT_SESSION      # Windows Terminal has the falling Japanese letters; the old black window would show boxes instead
$script:MxSet = '0123456789ABCDEFGHKLMNPRSTXZ<>*+-=:/\|#$%&?!'.ToCharArray()
if ($script:MxWide) { $script:MxSet = @($script:MxSet[0..9]) + @(0xFF66..0xFF9D | ForEach-Object { [char]$_ }) + @($script:MxSet[28..43]) }

function Mx-Glyph { $script:MxSet[$script:MxRnd.Next($script:MxSet.Count)] }
function Mx-Key { try { if ([Console]::KeyAvailable) { return $true } } catch { }; return $false }
function Mx-Open($title) {      # black glass, green letters
    if (-not $script:MxOn) { return }
    try {
        $Host.UI.RawUI.WindowTitle = "fr0gOS // $title"
        [Console]::BackgroundColor = 'Black'; [Console]::ForegroundColor = 'Green'
        Clear-Host
    } catch { }
}
function Mx-Rain([double]$sec = 1.8) {      # any key skips it
    if (-not $script:MxOn) { return }
    $old = $true; $enc = $null
    try {
        if ($script:MxWide) { $enc = [Console]::OutputEncoding; [Console]::OutputEncoding = [Text.Encoding]::UTF8 }
        try { $old = [Console]::CursorVisible } catch { }
        [Console]::CursorVisible = $false
        $w = [Console]::WindowWidth - 1; $h = [Console]::WindowHeight - 1
        Clear-Host; $top = [Console]::WindowTop
        $step = if ($script:MxWide) { 2 } else { 1 }
        $n = [Math]::Min(70, [int]($w / $step))
        $x = @(0..($n - 1) | ForEach-Object { $script:MxRnd.Next([int]($w / $step)) * $step })
        $y = @(0..($n - 1) | ForEach-Object { - $script:MxRnd.Next($h) })
        $len = @(0..($n - 1) | ForEach-Object { $script:MxRnd.Next(6, 18) })
        $was = @(0..($n - 1) | ForEach-Object { ' ' })
        $end = (Get-Date).AddSeconds($sec)
        while ((Get-Date) -lt $end -and -not (Mx-Key)) {
            for ($i = 0; $i -lt $n; $i++) {
                $r = $y[$i]
                if ($r -ge 0 -and $r -lt $h) { [Console]::SetCursorPosition($x[$i], $top + $r); [Console]::ForegroundColor = 'White'; $g = Mx-Glyph; [Console]::Write($g) } else { $g = $was[$i] }
                if ($r -ge 1 -and $r - 1 -lt $h) { [Console]::SetCursorPosition($x[$i], $top + $r - 1); [Console]::ForegroundColor = 'Green'; [Console]::Write($was[$i]) }
                $m = $r - [int]($len[$i] / 2)
                if ($m -ge 0 -and $m -lt $h) { [Console]::SetCursorPosition($x[$i], $top + $m); [Console]::ForegroundColor = 'DarkGreen'; [Console]::Write((Mx-Glyph)) }
                $t = $r - $len[$i]
                if ($t -ge 0 -and $t -lt $h) { [Console]::SetCursorPosition($x[$i], $top + $t); [Console]::Write($(if ($script:MxWide) { '  ' } else { ' ' })) }
                $was[$i] = $g; $y[$i]++
                if ($t -ge $h) { $y[$i] = - $script:MxRnd.Next(6); $x[$i] = $script:MxRnd.Next([int]($w / $step)) * $step }
            }
            Start-Sleep -Milliseconds 22
        }
    } catch { } finally {
        try { if ($enc) { [Console]::OutputEncoding = $enc } } catch { }
        try { while ([Console]::KeyAvailable) { [void][Console]::ReadKey($true) } } catch { }
        try { [Console]::CursorVisible = $old; [Console]::ForegroundColor = 'Green'; Clear-Host } catch { }
    }
}
function Mx-Type($t, $c = 'Green', [int]$ms = 14) {      # typed by nobody
    if (-not $script:MxOn) { Write-Host $t -ForegroundColor $c; return }
    $fast = $false
    foreach ($ch in $t.ToCharArray()) {
        Write-Host $ch -ForegroundColor $c -NoNewline
        if (-not $fast) { if (Mx-Key) { $fast = $true } else { Start-Sleep -Milliseconds $script:MxRnd.Next(3, 2 * $ms) } }
    }
    Write-Host ''
}
function Mx-Line($t, $c = 'Gray') {      # everything a tool says goes through here. What matters stays plain to read: red is bad, yellow is for you to do, white on green is good
    if (-not $script:MxOn) { Write-Host $t -ForegroundColor $c; return }
    $t = "$t"
    if (-not $t.Trim()) { Write-Host ''; return }
    if ($t -match '^\*{10,}$') { Write-Host ('  ' + ([string][char]0x2550) * 60) -ForegroundColor Green; return }
    if ($t -match '^\s*RESULT:' -and $t.Length -lt [Console]::WindowWidth - 6 -and -not (Mx-Key)) {      # it comes out of the noise
        for ($k = 0; $k -le 8; $k++) {      # always on this one line, never by moving about: a warning further up must stay
            $s = New-Object Text.StringBuilder
            foreach ($ch in $t.Trim().ToCharArray()) { [void]$s.Append($(if ($ch -eq ' ' -or $script:MxRnd.Next(8) -lt $k) { $ch } else { [char]$script:MxRnd.Next(33, 126) })) }
            Write-Host ("`r  " + $s) -ForegroundColor DarkGreen -NoNewline; Start-Sleep -Milliseconds 35
        }
        Write-Host "`r" -NoNewline
    }
    if ($t -match '^\s*RESULT:') {
        $fore = 'White'; $back = 'DarkGreen'
        if ($c -eq 'Red') { $back = 'DarkRed' } elseif ($c -eq 'Yellow') { $fore = 'Black'; $back = 'Yellow' }
        Write-Host '  ' -NoNewline; Write-Host $t.Trim() -ForegroundColor $fore -BackgroundColor $back; return
    }
    $map = @{ Gray = 'Green'; Green = 'White' }
    $use = if ($map.ContainsKey("$c")) { $map["$c"] } else { $c }
    Write-Host '  > ' -ForegroundColor DarkGreen -NoNewline; Write-Host $t.TrimStart() -ForegroundColor $use
}
function Mx-Banner($name) {
    if (-not $script:MxOn) { Write-Host ''; Write-Host "  $name" -ForegroundColor Green; return }
    $b = [string][char]0x2588
    foreach ($l in ' ### ####   ###   ####  ###   ####', '#    #   # #  ## #     #   # #    ', '###  ####  # # # #  ## #   #  ### ', '#    #  #  ##  # #   # #   #     #', '#    #   #  ###   ####  ###  #### ') {
        Write-Host ('    ' + $l.Replace('#', $b)) -ForegroundColor Green
    }
    Write-Host ''
    Write-Host '    ' -NoNewline; Write-Host " $name " -ForegroundColor Black -BackgroundColor Green -NoNewline
    Write-Host ("  node {0}  //  {1:HH:mm:ss}" -f $env:COMPUTERNAME, (Get-Date)) -ForegroundColor DarkGreen
    Write-Host ('    ' + ([string][char]0x2500) * 56) -ForegroundColor DarkGreen
}
function Mx-Start($name, $lines) {      # two or three seconds, or a key
    Mx-Open $name
    if (-not $script:MxOn) { return }
    Mx-Rain 1.8
    Write-Host ''
    foreach ($l in $lines) { Mx-Type "  $l" 'Green'; if (-not (Mx-Key)) { Start-Sleep -Milliseconds 160 } }
    try { while ([Console]::KeyAvailable) { [void][Console]::ReadKey($true) } } catch { }
    Write-Host ''
}
function Mx-Item($k, $t) {
    if (-not $script:MxOn) { Write-Host "  $k  $t"; return }
    Write-Host '    [' -ForegroundColor DarkGreen -NoNewline; Write-Host $k -ForegroundColor White -NoNewline; Write-Host '] ' -ForegroundColor DarkGreen -NoNewline; Write-Host $t -ForegroundColor Green
}
function Mx-Ask($t) {
    if (-not $script:MxOn) { return (Read-Host $t) }
    Write-Host ''
    Write-Host "  $t" -ForegroundColor DarkGreen
    Write-Host '  fr0g@pond:~# ' -ForegroundColor Green -NoNewline
    try { [Console]::ForegroundColor = 'White' } catch { }
    $a = [Console]::ReadLine()
    try { [Console]::ForegroundColor = 'Green' } catch { }
    if ($null -eq $a) { return '' }
    return $a
}
function Mx-Bar([double]$part, $text) {      # over the same line again and again, so it must never be wider than the window: one letter too many and every update starts a new line
    $part = [Math]::Max(0.0, [Math]::Min(1.0, $part))
    $cols = 80; try { if ([Console]::WindowWidth -gt 20) { $cols = [Console]::WindowWidth } } catch { }
    $room = $cols - 1
    $pct = '{0,3:n0}% ' -f [Math]::Floor(100 * $part)
    if (-not $script:MxOn) { $l = '  ' + $pct + $text; if ($l.Length -gt $room) { $l = $l.Substring(0, $room) }; Write-Host ("`r" + $l.PadRight($room)) -NoNewline; return }
    $text = "$text"
    $w = [Math]::Min(28, $room - 5 - $pct.Length - $text.Length)
    if ($w -lt 10) { $w = 10; $fit = [Math]::Max(0, $room - 5 - $pct.Length - $w); if ($text.Length -gt $fit) { $text = $text.Substring(0, $fit) } }
    $k = [int][Math]::Floor($w * $part)
    $rest = ''; for ($i = $k; $i -lt $w; $i++) { $rest += [char]$script:MxRnd.Next(33, 126) }
    Write-Host "`r  [" -ForegroundColor DarkGreen -NoNewline
    Write-Host (([string][char]0x2588) * $k) -ForegroundColor Green -NoNewline
    Write-Host ($rest + '] ') -ForegroundColor DarkGreen -NoNewline
    Write-Host ($pct + $text).PadRight($room - 5 - $w) -ForegroundColor White -NoNewline
}
function Mx-Clear {      # the line a bar was on, empty again
    $cols = 80; try { if ([Console]::WindowWidth -gt 20) { $cols = [Console]::WindowWidth } } catch { }
    Write-Host ("`r" + ' ' * ($cols - 1) + "`r") -NoNewline
}
function Mx-Live([double]$part, $text, [int]$frame) {      # a bar with a frog hopping along it, so you can see that it is alive. part < 0: nobody knows how far it is, he just hops
    $cols = 80; try { if ([Console]::WindowWidth -gt 20) { $cols = [Console]::WindowWidth } } catch { }
    $room = $cols - 1
    $spin = '|/-\'[$frame % 4]
    $known = $part -ge 0
    $part = [Math]::Max(0.0, [Math]::Min(1.0, $part))
    $pct = if ($known) { '{0,5:n1}% ' -f ([Math]::Floor(1000 * $part) / 10) } else { '' }
    $text = "$text"
    if (-not $script:MxOn) { $l = "  $spin $pct$text"; if ($l.Length -gt $room) { $l = $l.Substring(0, $room) }; Write-Host ("`r" + $l.PadRight($room)) -NoNewline; return }
    $w = [Math]::Min(30, $room - 8 - $pct.Length - $text.Length)
    if ($w -lt 10) { $w = 10; $fit = [Math]::Max(0, $room - 8 - $pct.Length - $w); if ($text.Length -gt $fit) { $text = $text.Substring(0, $fit) } }
    $frog = if ($frame % 4 -lt 2) { '@..@' } else { '@--@' }
    $k = if ($known) { [int][Math]::Floor($w * $part) } else { 0 }      # so much is done
    $lane = $w - 4                                                       # and he hops over all of it, there and back
    $at = $frame % (2 * $lane); if ($at -gt $lane) { $at = 2 * $lane - $at }
    Write-Host "`r  [" -ForegroundColor DarkGreen -NoNewline
    for ($i = 0; $i -lt $w; ) {
        if ($i -eq $at) { Write-Host $frog -ForegroundColor White -NoNewline; $i += 4; continue }
        $to = if ($i -lt $at) { $at } else { $w }
        if ($i -lt $k) { $e = [Math]::Min($to, $k); Write-Host (([string][char]0x2588) * ($e - $i)) -ForegroundColor Green -NoNewline; $i = $e }
        else { $r = ''; for ($q = $i; $q -lt $to; $q++) { $r += [char]$script:MxRnd.Next(33, 126) }; Write-Host $r -ForegroundColor DarkGreen -NoNewline; $i = $to }
    }
    Write-Host '] ' -ForegroundColor DarkGreen -NoNewline
    Write-Host "$spin " -ForegroundColor Green -NoNewline
    Write-Host ($pct + $text).PadRight($room - 7 - $w) -ForegroundColor White -NoNewline
}
