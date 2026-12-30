# Opens fr0g HOME: the goggles' plug and the two lights. Windows puts the window together from home_app.cs each time, so there is no .exe for it to be suspicious of
$dir = Split-Path $PSScriptRoot -Parent
$log = Join-Path $PSScriptRoot 'home_log.txt'
try {
    Add-Content $log ("{0:yyyy-MM-dd HH:mm:ss} opening" -f (Get-Date))
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    Add-Type -TypeDefinition ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'home_app.cs'))) -ReferencedAssemblies System.Windows.Forms, System.Drawing -IgnoreWarnings
    [Home]::Start($dir)
} catch {
    $m = ($_ | Out-String)
    Add-Content $log ("{0:yyyy-MM-dd HH:mm:ss} ERROR {1}" -f (Get-Date), $m)
    try { [void][Windows.Forms.MessageBox]::Show("It could not start:`n`n$m`nThis is in goggles\home_log.txt too. Tell Claude.", 'fr0g HOME') } catch { }
}
