# Takes SA off the lights on the Pocket. Channel 7 (lights) becomes SC and nothing else, and SA is left doing nothing. Every model is backed up first,
# only channel 7 (and a spare SA on channel 11) is touched, and each file is read back afterwards. If one is not right, the old one goes straight back.
param([string]$Root = '')
try { . (Join-Path $PSScriptRoot 'matrix.ps1') } catch {
    function Mx-Start($n, $l) { }; function Mx-Line($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }; function Mx-Banner($n) { Write-Host "  $n" -ForegroundColor Green }
}
$down = Split-Path $PSScriptRoot -Parent
$log = Join-Path $down 'pocket_no_sa_log.txt'
$enc = [Text.Encoding]::GetEncoding(28591)     # byte for byte: nothing in the file changes by being read
function Note($t) { Add-Content $log ('{0:HH:mm:ss} {1}' -f (Get-Date), $t) }
function Say($t, $c = 'Gray') { Mx-Line $t $c; Note $t }
function Val($b, $k) { if ($b -match ('(?m)^\s+(?:-\s+)?' + $k + ':\s*(.*?)\s*$')) { $Matches[1].Trim('"') } else { '' } }
$sa = '(?<![A-Za-z0-9])!?SA[0-2]?(?![A-Za-z0-9])'

function Fix-Model([string]$text) {     # returns the new text, or why not
    $nl = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
    $m = [regex]::Match($text, '(?m)^mixData:[ ]*\r?\n((?:[ ].*\r?\n)+)')
    if (-not $m.Success) { return @{ why = 'no mixer in it' } }
    $body = $m.Groups[1].Value
    $blocks = @([regex]::Split($body, '(?m)(?=^ -)') | Where-Object { $_ -ne '' })
    $out = @(); $done = $false; $was = @(); $order = @()
    foreach ($b in $blocks) {
        $ch = Val $b 'destCh'; $src = Val $b 'srcRaw'; $sw = Val $b 'swtch'
        if ($ch -notmatch '^\d+$' -or -not $src) { return @{ why = 'a mixer line I cannot read' } }
        $uses = ($src -match "^$sa`$") -or ($sw -match "^$sa`$")
        if ([int]$ch -eq 6) {
            $was += ('{0} weight {1} {2} when {3}' -f $src, (Val $b 'weight'), (Val $b 'mltpx'), $sw)
            if (-not $done) {
                $out += (@(' -', '   weight: 100', '   destCh: 6', '   srcRaw: SC', '   carryTrim: 0', '   mixWarn: 0', '   mltpx: ADD', '   speedPrec: 0', '   offset: 0', '   swtch: "NONE"',
                    '   flightModes: 000000000', '   delayUp: 0', '   delayDown: 0', '   speedUp: 0', '   speedDown: 0', '   name: ""') -join $nl) + $nl
                $done = $true
            }
            continue
        }
        if ($uses) {
            if ([int]$ch -eq 10) { $was += "CH11 was $src"; continue }
            return @{ why = ('SA also works channel {0}, so I left it alone' -f ([int]$ch + 1)); was = $was }
        }
        $out += $b
    }
    if (-not $done) { return @{ why = 'nothing on channel 7' } }
    $new = $text.Substring(0, $m.Groups[1].Index) + ($out -join '') + $text.Substring($m.Groups[1].Index + $m.Groups[1].Length)
    return @{ text = $new; was = $was; left = @([regex]::Matches($new, '(?m)^.*' + $sa + '.*$') | ForEach-Object { $_.Value.Trim() }) }
}

Mx-Start 'POCKET: NO SA' @('Hello, fr0g.', 'Looking for the radio...')
Mx-Banner 'POCKET: NO SA'
Write-Host ''
Note '----'
function Find-Pocket { Get-CimInstance Win32_LogicalDisk | ForEach-Object { $_.DeviceID + '\' } | Where-Object { (Test-Path (Join-Path $_ 'MODELS\model00.yml')) -and (Test-Path (Join-Path $_ 'RADIO\radio.yml')) } | Select-Object -First 1 }
if (-not $Root) {
    $Root = Find-Pocket
    if (-not $Root) {
        Say 'Turn the Pocket on, plug it in, and pick USB Storage on it. Waiting...' 'Yellow'
        for ($i = 0; $i -lt 90 -and -not $Root; $i++) { Start-Sleep -Seconds 2; $Root = Find-Pocket }
    }
    if (-not $Root) { Say 'RESULT: NO RADIO FOUND. Nothing was changed. Run this again.' 'Yellow'; exit }
}
Say "Found the Pocket ($Root)"
$models = Join-Path $Root 'MODELS'
$back = Join-Path $down ('pocket_backup_{0:yyyyMMdd_HHmmss}' -f (Get-Date))
New-Item -ItemType Directory $back | Out-Null
$all = @(Get-ChildItem $models -Filter 'model*.yml' | Sort-Object Name)
foreach ($f in $all) {
    $to = Join-Path $back $f.Name; Copy-Item $f.FullName $to
    if ((Get-FileHash $f.FullName).Hash -ne (Get-FileHash $to).Hash) { Say 'RESULT: THE BACKUP DID NOT COPY RIGHT. Nothing was changed.' 'Red'; exit }
}
Say ('Backed up {0} models to {1}' -f $all.Count, (Split-Path $back -Leaf))

$good = @(); $bad = @(); $seen = @()
foreach ($f in $all) {
    $text = $enc.GetString([IO.File]::ReadAllBytes($f.FullName))
    $name = if ($text -match '(?m)^\s+name:\s*"(Mk-(?:4-1|4-2|5-1|6-1))"') { $Matches[1] } else { '' }
    if (-not $name -or $f.Name -notmatch '^model0[0-3]\.yml$') { continue }      # his four quads. The old copies are for POCKET_CLEAN
    $seen += $name
    $r = Fix-Model $text
    Note ("$name channel 7 was: " + ($r.was -join ' | '))
    if ($r.why) { $bad += $name; Say "${name}: $($r.why)" 'Yellow'; continue }
    foreach ($l in $r.left) { Note "$name still mentions SA: $l" }
    if ($r.text -ceq $text) { $good += $name; Say "${name}: already SC only"; continue }
    $bytes = $enc.GetBytes($r.text); $ok = $false
    try { [IO.File]::WriteAllBytes($f.FullName, $bytes); $ok = ($enc.GetString([IO.File]::ReadAllBytes($f.FullName)) -ceq $r.text) } catch { Note "$_" }
    if ($ok) { $good += $name; Say "${name}: SA is off the lights. SC only, checked" }
    else { $bad += $name; Copy-Item (Join-Path $back $f.Name) $f.FullName -Force; Say "${name}: did not save right, so I put the old one back" 'Red' }
}
Write-Host ''
if (-not $seen.Count) { Say 'RESULT: YOUR QUADS ARE NOT ON THIS RADIO. Nothing was changed.' 'Yellow'; exit }
if ($bad.Count) { Say ('RESULT: NOT ALL DONE. Left alone: ' + ($bad -join ', ') + '. Tell Claude.') 'Yellow' }
else { Say ('RESULT: SA IS FREE ON ' + ($good -join ', ') + '.') 'Green' }
Say 'Eject the drive, unplug the Pocket, then turn it off and on.' 'Yellow'
Say 'Then check: SC away = off, middle = high beams, towards you = police.' 'Yellow'
