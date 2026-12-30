# Puts fr0gOS 4.9 on 5-1 over USB. It only touches a quad that says it is MK5-1 on a CRAZYBEE473 board. First it saves the settings and the whole old firmware,
# then flashes (the settings area is left alone), reads every byte back, restarts the quad and checks the settings are the same as before.
param([string]$Port = '', [string]$Dfu = '', [int]$Wait = 1000)
try { . (Join-Path $PSScriptRoot 'matrix.ps1') } catch {
    function Mx-Start($n, $l) { }; function Mx-Line($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }; function Mx-Banner($n) { Write-Host "  $n" -ForegroundColor Green }; function Mx-Ask($t) { Read-Host $t }
}
$Down = Split-Path $PSScriptRoot -Parent
$Out = Join-Path $Down 'quad_audit'
if (-not (Test-Path $Out)) { New-Item -ItemType Directory $Out | Out-Null }
$Log = Join-Path $Out 'flash_log.txt'
$Mark = Join-Path $Out 'flash_5-1_not_finished.txt'
$Fw = Join-Path $PSScriptRoot 'flash'
if (-not $Dfu) { $Dfu = Join-Path $Fw 'dfu-util.exe' }
$NewBuild = 'Dec 28 2026 / 10:47:05'
$Parts = @(     # the start goes on last, so a half-done flash never looks finished
    @{ file = (Join-Path $Fw '5-1_4.9_main.bin'); at = '0x08006000'; size = 402976; sha = '2ce63cf99f86d29c45020cd76ac760953eafc7f2024ba8493511f278e4a94c06' },
    @{ file = (Join-Path $Fw '5-1_4.9_start.bin'); at = '0x08000000'; size = 480; sha = '67bae625aa3431937e8496a80d9c2d65f83b1f453641fa783d7ac1c2e259c3a5' })
function Note($t) { Add-Content $Log ('{0:HH:mm:ss} {1}' -f (Get-Date), $t) }
function Say($t, $c = 'Gray') { Mx-Line $t $c; Note $t }
function Nap([double]$s) { Start-Sleep -Milliseconds ([int]($s * $Wait)) }
function Sha($f) { (Get-FileHash $f -Algorithm SHA256).Hash.ToLower() }
function Find-Port {
    if ($Port) { if (Test-Path $Port) { return $Port } else { return '' } }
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
function Read-Quad {     # version and settings, several goes, because a quad that has just started can be slow to answer
    for ($i = 0; $i -lt 6; $i++) {
        $s = $null
        try {
            $p = Find-Port
            if ($p) {
                $s = Open-Quad $p; $v = Ask $s 'version'
                if ($v -match 'Betaflight') { $d = Ask $s 'diff all' 400 25000; if ($d -match '(?m)^save\s*$') { return @{ s = $s; ver = $v; diff = $d } } }
            }
        } catch { Note $_.Exception.Message }
        if ($s) { try { $s.Close() } catch { } }
        Nap 2
    }
    return $null
}
function Settings($d) {      # the commands of one 'diff all', from its start to its save, without the wrapping
    $m = [regex]::Match($d, '(?ms)^batch start\s*$(.*?)^save\s*$'); if (-not $m.Success) { return @() }
    @($m.Groups[1].Value -split "`r?`n" | ForEach-Object { $_.Trim() } | Where-Object { $_ -and $_ -notmatch '^#' -and $_ -notmatch '^batch ' })
}
function Placed($d) { $in = ''; Settings $d | ForEach-Object { if ($_ -match '^(rate)?profile \d$') { $in = $_ }; "[$in] $_" } }      # each one with the profile it sits in
function Differ($a, $b) { $x = @(Placed $a); $y = @(Placed $b); if (-not $x.Count -or -not $y.Count) { return @('no settings read') }; @(Compare-Object $x $y | ForEach-Object { $_.SideIndicator + ' ' + $_.InputObject }) }
function Run-Dfu([string[]]$a) {
    $t = (& $Dfu @a 2>&1 | ForEach-Object { "$_" }) -join "`n"; $script:Rc = $LASTEXITCODE
    $t = [regex]::Replace($t, '[^\n]*\r(?!\n)', '')     # only the end of each progress bar
    Note ("dfu-util $($a -join ' ')`n$t`nexit $script:Rc"); return $t
}
function Dfu-State {     # none, one, driver, many
    $t = Run-Dfu @('-l')
    $n = @([regex]::Matches($t, 'Found DFU: \[0483:df11\][^\n]*path="([^"]+)"') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique).Count
    if ($n -eq 1) { return 'one' }; if ($n -gt 1) { return 'many' }
    if ($t -match 'Cannot open DFU device 0483:df11') { return 'driver' }
    if (-not $Port) { if (Get-CimInstance Win32_PnPEntity | Where-Object { $_.PNPDeviceID -match 'VID_0483&PID_DF11' }) { return 'driver' } }
    return 'none'
}
function Leave { [void](Run-Dfu @('-d', '0483:df11', '-a', '0', '-s', '0x08000000:480:leave', '-U', (Join-Path $Work 'leave.bin'))) }
function Stop-Here($t, $c = 'Red') { Say "RESULT: $t" $c; exit }

if (-not $Port) { Mx-Start 'FLASH 5-1' @('Hello, fr0g.', 'New firmware for 5-1: fr0gOS 4.9') }
Mx-Banner 'FLASH 5-1'
Write-Host ''; Note '----'
if (-not (Test-Path $Dfu)) { Stop-Here 'THE FLASHER IS MISSING. Nothing was changed. Tell Claude.' }
foreach ($x in $Parts) { if (-not (Test-Path $x.file) -or (Sha $x.file) -ne $x.sha) { Stop-Here 'THE FIRMWARE FILE IS DAMAGED. Nothing was changed. Tell Claude.' } }
$Work = Join-Path ([IO.Path]::GetTempPath()) ('fr0g_' + [guid]::NewGuid().ToString('N')); New-Item -ItemType Directory $Work | Out-Null
$Tag = '{0:yyyyMMdd_HHmmss}' -f (Get-Date)

$t = ''; try { $t = Run-Dfu @('-V') } catch { Note "$_" }
if ($t -notmatch 'dfu-util 0\.11') { Stop-Here 'WINDOWS WOULD NOT RUN THE FLASHER. Nothing was changed. Tell Claude.' }
Say 'Battery OUT. Close Betaflight. Unplug the radio and the other quads.' 'Yellow'
Say 'Plug 5-1 in by USB.' 'Yellow'
$before = ''; $resume = $false; $flashed = $false; $state = ''
for ($i = 0; $i -lt 150; $i++) {
    if (Find-Port) { break }
    if ($i % 3 -eq 0) { $state = Dfu-State; if ($state -ne 'none') { break } }
    Nap 1
}
if (Find-Port) {
    Nap 4; Say 'Reading it...'
    $q = Read-Quad
    if (-not $q) { Stop-Here 'IT DID NOT ANSWER. Nothing was changed. Close Betaflight, unplug it, plug it back in and run this again.' }
    $before = $q.diff; $all = $q.ver + "`r`n" + $q.diff
    if ($all -notmatch '(?m)^set craft_name = MK5-1\s*$' -or $all -notmatch 'board_name:? CRAZYBEE473') { try { $q.s.Write("exit`r`n"); $q.s.Close() } catch { }; Stop-Here 'THAT IS NOT 5-1. Nothing was changed.' 'Yellow' }
    if ($q.ver -match [regex]::Escape($NewBuild)) { try { $q.s.Write("exit`r`n"); $q.s.Close() } catch { }; if (-not (Test-Path $Mark)) { Stop-Here '5-1 IS ALREADY ON 4.9.' 'Green' }
        $flashed = $true; $keep = (Get-Content $Mark | Select-Object -First 1).Trim(); $before = Get-Content $keep -Raw; Say 'It has 4.9 on it. Checking its settings...' }
  if (-not $flashed) {
    $keep = Join-Path $Out "MK5-1_settings_before_flash_$Tag.txt"; Set-Content $keep $all
    if (@(Settings $before).Count -lt 50 -or (Get-Item $keep).Length -lt 1000) { Stop-Here 'I COULD NOT SAVE ITS SETTINGS. Nothing was changed.' }
    Say 'This is 5-1. Settings saved.'
    if (-not $Port) { [void](Mx-Ask 'Battery out? Press Enter to flash it') }
    $q.s.Write("bl rom`r`n"); Nap 0.5; try { $q.s.Close() } catch { }
    Say 'Switching it to flashing mode...'
    for ($i = 0; $i -lt 20; $i++) { Nap 1; $state = Dfu-State; if ($state -ne 'none') { break } }
  }
} elseif ($state -ne 'none' -and $state -ne '') {
    if (-not (Test-Path $Mark)) { Stop-Here 'A QUAD IS IN FLASHING MODE BUT I DID NOT PUT IT THERE. Unplug it, plug it back in and run this again.' 'Yellow' }
    $resume = $true; $keep = (Get-Content $Mark | Select-Object -First 1).Trim(); $before = Get-Content $keep -Raw
    Say 'Carrying on with the flash that did not finish.' 'Yellow'
} else { Stop-Here 'NO QUAD FOUND. Nothing was changed. Run this again.' 'Yellow' }

if (-not $flashed) {
if ($state -eq 'none') { Stop-Here 'IT DID NOT GO INTO FLASHING MODE. Nothing was changed. Unplug it, plug it back in and run this again.' }
if ($state -eq 'many') { Stop-Here 'MORE THAN ONE THING IS IN FLASHING MODE. Nothing was changed. Unplug the others.' }
if ($state -eq 'driver') { Stop-Here 'WINDOWS WILL NOT LET ME INTO FLASHING MODE (driver). Nothing was changed. Unplug it and tell Claude.' }

if (-not $resume) {
    Say 'Saving the old firmware, in case you want it back. Leave it plugged in...'
    $old = Join-Path $Out "MK5-1_old_firmware_$Tag.bin"
    [void](Run-Dfu @('-d', '0483:df11', '-a', '0', '-s', '0x08000000:524288', '-U', $old))
    if (-not (Test-Path $old) -or (Get-Item $old).Length -ne 524288) { Leave; Stop-Here 'I COULD NOT SAVE THE OLD FIRMWARE, so I stopped. Nothing was changed. Unplug it and tell Claude.' }
}
Set-Content $Mark $keep
$ok = $false
for ($go = 1; $go -le 3 -and -not $ok; $go++) {
    Say $(if ($go -eq 1) { 'FLASHING. Do not unplug it. About a minute...' } else { "Going again ($go of 3). Do not unplug it..." }) 'Yellow'
    $wrote = $true
    foreach ($x in $Parts) {
        $t = Run-Dfu @('-d', '0483:df11', '-a', '0', '-s', $x.at, '-D', $x.file)
        if ($script:Rc -ne 0 -or $t -notmatch 'File downloaded successfully') { $wrote = $false; break }
    }
    if ($wrote) {
        Say 'Reading it back to check every byte...'
        $ok = $true
        foreach ($x in $Parts) {
            $f = Join-Path $Work ("check_{0}_{1}.bin" -f $go, $x.at)
            [void](Run-Dfu @('-d', '0483:df11', '-a', '0', '-s', "$($x.at):$($x.size)", '-U', $f))
            if (-not (Test-Path $f) -or (Sha $f) -ne $x.sha) { $ok = $false; Note "readback of $($x.at) differs" }
        }
    }
    if (-not $ok) { Nap 2 }
}
if (-not $ok) { Stop-Here 'THE FLASH DID NOT TAKE. LEAVE 5-1 PLUGGED IN and run this again, it carries on. Do not fly it.' }
Say 'Every byte is right. Restarting it...'
Leave
Nap 6
}
for ($i = 0; $i -lt 90 -and -not (Find-Port); $i++) { if ($i -eq 6) { Say 'Unplug 5-1 and plug it back in.' 'Yellow' }; Nap 1 }
if (-not (Find-Port)) { Stop-Here '4.9 IS ON IT, BUT IT HAS NOT COME BACK. Unplug it, plug it in and run this again to check it.' 'Yellow' }
Nap 4; $q = Read-Quad
if (-not $q) { Stop-Here '4.9 IS ON IT, BUT IT DID NOT ANSWER. Unplug it, plug it in and run this again to check it. Do not fly it yet.' 'Yellow' }
$isNew = $q.ver -match [regex]::Escape($NewBuild)
$diff = @(Differ $before $q.diff)
if ($isNew -and $diff.Count) {
    Note ("settings changed:`n" + ($diff -join "`n"))
    Say 'Its settings changed, so I am putting yours back...' 'Yellow'
    $err = @()
    foreach ($c in (Settings $before)) { $r = Ask $q.s $c 15 4000; if ($r -match '###ERROR|INVALID|UNKNOWN|OUTSIDE' -or $r -notmatch '\n# $') { $err += $c } }
    if ($err.Count) { Note ('refused: ' + ($err -join ' | ')) }
    $q.s.Write("save`r`n"); Nap 1; try { $q.s.Close() } catch { }
    Nap 6; $q = Read-Quad
    if (-not $q) { Stop-Here '4.9 IS ON IT, BUT I COULD NOT CHECK ITS SETTINGS. Do not fly it. Tell Claude.' }
    $diff = @(Differ $before $q.diff)
}
Set-Content (Join-Path $Out "MK5-1_settings_after_flash_$Tag.txt") ($q.ver + "`r`n" + $q.diff)
try { $q.s.Write("exit`r`n"); Start-Sleep -Milliseconds 300; $q.s.Close() } catch { }
if (-not $isNew) { Note $q.ver; Stop-Here 'IT IS NOT SHOWING 4.9. Do not fly it. Tell Claude.' }
if ($diff.Count) { Note ($diff -join "`n"); Stop-Here '4.9 IS ON IT, BUT ITS SETTINGS ARE NOT RIGHT. Do not fly it. Tell Claude.' }
Move-Item $Mark (Join-Path $Out "flash_5-1_finished_$Tag.txt") -Force
Say 'RESULT: 5-1 IS ON 4.9. SETTINGS ALL THE SAME.' 'Green'
Say 'Unplug USB, plug in a battery and try arm, disarm, SC, and the trigger on a few guns.' 'Yellow'
