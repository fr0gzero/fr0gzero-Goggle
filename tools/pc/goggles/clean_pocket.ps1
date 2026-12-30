# Deletes the seven old copies (model04 to model10) from the Pocket. Only a file that is exactly the one in the backup is touched.
# The green look. Without it the tool works just the same, in plain text
try { . (Join-Path $PSScriptRoot 'matrix.ps1') } catch {
    function Mx-Start($n, $l) { }; function Mx-Line($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }; function Mx-Banner($n) { Write-Host "  $n" -ForegroundColor Green }
    function Mx-Item($k, $t) { Write-Host "  $k  $t" }; function Mx-Ask($t) { Read-Host $t }; function Mx-Bar($p, $t) { Write-Host ("`r  {0,3:n0} %  {1}          " -f (100 * $p), $t) -NoNewline }; function Mx-Open($t) { }
}
$back = Join-Path (Split-Path $PSScriptRoot -Parent) "pocket_backup_28dec\MODELS"
$log = Join-Path (Split-Path $PSScriptRoot -Parent) "pocket_clean_log.txt"
function Say($t, $c = "Gray") { Mx-Line $t $c; Add-Content $log ("{0:HH:mm:ss} {1}" -f (Get-Date), $t) }
$want = @{
    "model04.yml" = "025dc8e9cdbc451b6c450b24a0c650e3d25de75bb2afe1f8253e7835d2397ae4"
    "model05.yml" = "57305ff32d208e533d26ea94f241bdea82ba17a4abbb98671cbbc2213034e424"
    "model06.yml" = "57305ff32d208e533d26ea94f241bdea82ba17a4abbb98671cbbc2213034e424"
    "model07.yml" = "57305ff32d208e533d26ea94f241bdea82ba17a4abbb98671cbbc2213034e424"
    "model08.yml" = "3290f18b7290184b5bcf0ac28e1a9fac44fcdf22df804a668758f07805ef03ef"
    "model09.yml" = "3290f18b7290184b5bcf0ac28e1a9fac44fcdf22df804a668758f07805ef03ef"
    "model10.yml" = "3290f18b7290184b5bcf0ac28e1a9fac44fcdf22df804a668758f07805ef03ef"
}
Mx-Start 'POCKET CLEAN' @('Hello, fr0g.', 'Looking for the radio...')
Mx-Banner 'POCKET CLEAN'
Write-Host ''
$root = Get-CimInstance Win32_LogicalDisk | ForEach-Object { $_.DeviceID + '\' } | Where-Object { (Test-Path (Join-Path $_ 'MODELS\model00.yml')) -and (Test-Path (Join-Path $_ 'RADIO\radio.yml')) } | Select-Object -First 1
if (-not $root) { Say 'RESULT: NO RADIO FOUND. Plug the Pocket in, pick USB Storage on it, and run this again.' 'Yellow'; exit }
$radio = Get-Content (Join-Path $root 'RADIO\radio.yml') -Raw
$gone = 0; $left = @()
foreach ($n in ($want.Keys | Sort-Object)) {
    $f = Join-Path $root "MODELS\$n"; $b = Join-Path $back $n
    if (-not (Test-Path $f)) { continue }
    if ($radio -match ('currModelFilename:\s*"?' + [regex]::Escape($n)) -or $radio -match ('(?m)^currModel:\s*' + [int]$n.Substring(5, 2) + '\s*$')) { $left += "$n (it is the one selected on the radio)"; continue }
    if (-not (Test-Path $b) -or (Get-FileHash $b).Hash -ne $want[$n]) { $left += "$n (no good backup)"; continue }
    if ((Get-FileHash $f).Hash -ne $want[$n]) { $left += "$n (it has changed since the backup)"; continue }
    Remove-Item $f; if (Test-Path $f) { $left += "$n (would not delete)" } else { $gone++; Say "deleted $n" }
}
Say ('Still on the radio: ' + ((Get-ChildItem (Join-Path $root 'MODELS') -Filter 'model*.yml' | Sort-Object Name | ForEach-Object { $_.Name }) -join ', '))
if ($left.Count) { Say ('Left alone: ' + ($left -join '; ')) 'Yellow' }
Say "RESULT: $gone OLD MODELS DELETED. Eject the drive before you unplug the Pocket." 'Green'
