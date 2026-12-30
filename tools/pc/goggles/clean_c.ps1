# Empties the recycle bin and clears old temporary files on C:. Shows everything first; nothing goes until Y is typed.
# Only the known temp folders below, only things nobody has touched for two days. Whatever is in use is skipped. Links are never followed.
param([string[]]$Folders, [switch]$NoBin)
. (Join-Path $PSScriptRoot 'matrix.ps1')
$old = (Get-Date).AddDays(-2)
if (-not $Folders) { $Folders = @((Join-Path $env:LOCALAPPDATA 'Temp'), (Join-Path $env:LOCALAPPDATA 'CrashDumps'), (Join-Path $env:LOCALAPPDATA 'Microsoft\Windows\WER')) }
function Size-Text([double]$b) { if ($b -ge 1GB) { '{0:n1} GB' -f ($b / 1GB) } else { '{0:n0} MB' -f ($b / 1MB) } }
function Is-Link($i) { ($i.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 }
function Look($i) {      # how big, and is all of it old? Links inside: leave the whole thing alone
    if (Is-Link $i) { return $null }
    if (-not $i.PSIsContainer) { if ($i.LastWriteTime -lt $old -and $i.CreationTime -lt $old) { return [double]$i.Length } else { return $null } }
    if ($i.LastWriteTime -ge $old) { return $null }
    $err = $null; $sum = 0.0
    foreach ($f in @(Get-ChildItem -LiteralPath $i.FullName -Recurse -Force -ErrorAction SilentlyContinue -ErrorVariable err)) {
        if ((Is-Link $f) -or $f.LastWriteTime -ge $old) { return $null }
        if (-not $f.PSIsContainer) { $sum += $f.Length }
    }
    if ($err) { return $null }
    return $sum
}
Mx-Start 'CLEAN C' @('looking for dead weight...')
Mx-Banner 'CLEAN C'
$go = @(); $total = 0.0
foreach ($d in $Folders) {
    if (-not $d -or -not (Test-Path -LiteralPath $d)) { continue }
    $n = 0; $s = 0.0
    foreach ($i in @(Get-ChildItem -LiteralPath $d -Force -ErrorAction SilentlyContinue)) {
        if ($i.Name -match 'claude|anthropic') { continue }      # he may be working right now
        $z = Look $i
        if ($null -ne $z) { $go += $i; $n++; $s += $z }
    }
    $total += $s
    Mx-Line ('{0,8}  {1} old things in {2}' -f (Size-Text $s), $n, $d)
}
$bin = @()
if (-not $NoBin) {
    try { $bin = @((New-Object -ComObject Shell.Application).Namespace(10).Items()) } catch { }
    Mx-Line ''
    Mx-Line ('RECYCLE BIN: {0} things. The biggest:' -f $bin.Count)
    $show = @($bin | ForEach-Object { [pscustomobject]@{ N = $_.Name; S = [double]$_.ExtendedProperty('Size') } } | Sort-Object S -Descending | Select-Object -First 15)
    foreach ($b in $show) { Mx-Line ('{0,8}  {1}' -f (Size-Text $b.S), $b.N) }
}
Mx-Line ''
Mx-Line 'All of this goes for good. It can NOT be brought back.' 'Yellow'
if ((Mx-Ask 'Type Y to delete it all, anything else to stop') -notmatch '^\s*y(es)?\s*$') { Mx-Line 'RESULT: NOTHING DELETED' 'Yellow'; return }
$done = 0; $busy = 0
foreach ($i in $go) {
    try {
        if ($i.PSIsContainer) { [IO.Directory]::Delete($i.FullName, $true) } else { [IO.File]::Delete($i.FullName) }
        $done++
    } catch { $busy++ }
}
Mx-Line "$done temp things deleted, $busy were in use and stayed (that is fine)"
if (-not $NoBin -and $bin.Count) {
    try { Clear-RecycleBin -Force -ErrorAction Stop } catch { }
    $left = @((New-Object -ComObject Shell.Application).Namespace(10).Items()).Count
    if ($left) { Mx-Line "$left things are still in the recycle bin" 'Red' } else { Mx-Line 'Recycle bin empty' }
}
foreach ($v in 'C', 'D') { $p = Get-PSDrive $v -ErrorAction SilentlyContinue; if ($p) { Mx-Line ('{0}: {1} free' -f $v, (Size-Text $p.Free)) } }
Mx-Line 'RESULT: CLEAN' 'Green'
