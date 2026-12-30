# Load only local routines. Substitute every communication method.
$ErrorActionPreference='Stop'
$Tool=Split-Path $PSScriptRoot -Parent
$Down=Split-Path $Tool -Parent
$Library='D:\Downloads\AR_card_fix'
$script:Ip='127.0.0.1'
$err=$null
$ast=[Management.Automation.Language.Parser]::ParseFile((Join-Path $Tool 'goggles.ps1'),[ref]$null,[ref]$err)
if($err.Count){throw $err[0]}
foreach ($f in $ast.FindAll({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -in 'Md5','Local-Pair','Do-Install','Card-Ok'},$true)) {
 . ([scriptblock]::Create($f.Extent.Text))
}
function Say {}
function Need-Goggles { return $true }
function Get-State {return $script:state}
function Wait-Restart($v,$boot) { $script:observed=$v }
function Run-Live($cmd,$label) {
 if ($cmd -notlike 'scp *' -or $cmd -notmatch ':/mnt/extsd/AR/lab-\d+/(rec|app|go) ') {throw "Unexpected send $cmd"}
 $script:sent++; return 0
}
function Ssh-Out($cmd,$stdin) {
 if ($cmd -match '^sh -s -- (\d+) ([0-9.]+) [a-f0-9]{32} [a-f0-9]{32} check$') {
   $script:testId=$Matches[1]
   if ($script:simulateBusy){return 'RESULT: BAD recording'}
   return 'RESULT: OK idle'
 }
 if ($cmd -like 'mkdir *'){return 'READY'}
 if ($cmd -like 'md5sum *'){return ((Md5 (Join-Path $Tool 'install.sh'))+'  go')}
 if ($cmd -like 'cd *'){return 'STARTED'}
 if ($cmd -like 'cat */result'){return @("RUN $script:testId",'RESULT: OK 12.1')}
 throw "Unexpected step $cmd"
}
$old=Local-Pair '11.6'
$script:state=@{Platform='HDZGOGGLE2';Free=200;Game=$true;Boot='mock';Card='ok';Md5=@{HDZGOGGLE=$old['HDZGOGGLE.md5'];record=$old['record.md5']}}
$script:sent=0
$script:simulateBusy=$true
try { Do-Install '12.1'; throw 'Accepted busy' } catch { if ($_.Exception.Message -notlike 'Preflight stopped*') {throw} }
if ($script:sent) {throw 'Sent while busy'}
$script:simulateBusy=$false
Do-Install '12.1'
if ($script:observed -ne '12.1' -or $script:sent -ne 3){throw 'Pair not staged'}
$script:state.Md5.record='unknown'
try {Do-Install '12.1';throw 'Accepted unknown'}catch{if($_.Exception.Message -notlike 'Unrecognised*'){throw}}
if ($script:sent -ne 3){throw 'Unmatched pair staged'}
Write-Output 'PASS simulated Windows bench install, idle guard, known pair, unique staging, start check and mixed-pair refusal'

