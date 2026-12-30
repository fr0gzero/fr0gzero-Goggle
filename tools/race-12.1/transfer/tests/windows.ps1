# Local-only test. Parse the functions, never run the launcher or contact a device.
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$tool = Split-Path $here -Parent
$errors = $null
$ast = [Management.Automation.Language.Parser]::ParseFile((Join-Path $tool 'goggles.ps1'),[ref]$null,[ref]$errors)
if ($errors.Count) { throw ($errors | Out-String) }
foreach ($function in $ast.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -in 'Get-TransferScript','Get-Rest','Get-One','Do-Video' },$true)) {
    . ([scriptblock]::Create($function.Extent.Text))
}
function Note($x) { $script:noteText = $x }
function Say($x) { $script:resultText = $x }
function Mx-Line {}
function Mx-Live {}
function Connect-Goggles { $script:tries++; $script:scenario='ok'; return $true }
function Need-Goggles { return $true }
function Get-State { return @{ Game=$true; Running=$script:version } }
function Do-Logs {}
function Ssh-Out { return $script:listing }
function Start-VideoStream($name,[long]$size,[long]$block,$mode) {
    $script:streams++
    $script:usedMode=$mode
    $i = New-Object Diagnostics.ProcessStartInfo
    $i.FileName = (Get-Command python).Source
    $i.Arguments = """$here\fake_stream.py"" $name $size $block $script:scenario"
    $i.UseShellExecute = $false; $i.RedirectStandardInput = $true; $i.RedirectStandardOutput = $true; $i.CreateNoWindow = $true
    return [Diagnostics.Process]::Start($i)
}
function Confirm-Test($value,$message) {
    if (-not $value) { throw "$message. Last note $script:noteText, result $script:resultText" }
}
$root = Join-Path $here ('test-' + [Guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $root
$fixture = Join-Path $here 'fixture.bin'
$size = 1024*1024+19756
$data = New-Object byte[] $size
(New-Object Random 911).NextBytes($data)
[IO.File]::WriteAllBytes($fixture,$data)
$expected = (Get-FileHash -Algorithm SHA256 -LiteralPath $fixture).Hash
$name='hdz_0989.ts'
foreach ($kind in 'ok','pause','fail','fullfail','disconnected','bad_prefix','short','large','overlength') {
    $Down = Join-Path $root $kind
    $null = New-Item -ItemType Directory -Path $Down
    $part = Join-Path $Down "$name.$size.part"
    $final = Join-Path $Down $name
    $script:scenario=$kind; $script:tries=0
    if ($kind -eq 'bad_prefix') { [IO.File]::WriteAllBytes($part,[byte[]]$data[0..90000]) }
    if ($kind -eq 'overlength') { [IO.File]::WriteAllBytes($part,[byte[]]($data+[byte]7)) }
    $ok = Get-One $name $size
    if ($kind -notin 'ok','disconnected') {
        Confirm-Test (-not $ok -and -not (Test-Path $final) -and (Test-Path $part)) "$kind must stop and keep partial"
        Confirm-Test ($script:tries -eq 0) "$kind must not retry"
        if ($kind -in 'large','overlength') { continue }
        if ($kind -eq 'bad_prefix') { Confirm-Test ((Get-Item $part).Length -eq 90001) 'Mismatched prefix changed a partial' }
        $script:scenario='ok'
        $ok = Get-One $name $size
    }
    if ($kind -eq 'disconnected') { Confirm-Test ($script:tries -eq 1) 'Lost transport retry' }
    Confirm-Test ($ok -and (Test-Path $final) -and -not (Test-Path $part)) "$kind final missing"
    Confirm-Test ((Get-FileHash -Algorithm SHA256 -LiteralPath $final).Hash -eq $expected) "$kind data mismatch"
}
foreach ($version in '11.2','12.1','') {
    $script:version=$version
    $Down = Join-Path $root ("mode-" + $version)
    $null = New-Item -ItemType Directory -Path $Down
    $script:scenario='pause'; $script:streams=0
    $script:listing = @("VIDEO hdz_0141.ts $size","VIDEO hdz_0142.ts $size")
    Do-Video
    $want = [int]($version -eq '12.1')
    Confirm-Test ($script:streams -eq $want) 'Paused batch or unavailable version guard'
    if ($want) { Confirm-Test ($script:usedMode -eq 'guard') 'Version guard mismatch' }
    $script:listing = @('VIDEO ../wrong.ts 111', 'VIDEO hdz_0201.ts 111')
    Do-Video
    Confirm-Test ($script:streams -eq $want) 'Invalid path allowed'
}
Write-Output "Windows tests passed on PowerShell $($PSVersionTable.PSVersion)"
