# Checks the "Check for updates now" button and the daily check, without the internet. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
$a = $code.IndexOf('# Reads what GitHub said'); $b = $code.IndexOf('# Downloads the new version, checks it', $a)
$ErrorActionPreference = 'SilentlyContinue'
. ([scriptblock]::Create($code.Substring($a, $b - $a)))
$version = '5.1'; $noCheckFile = Join-Path ([IO.Path]::GetTempPath()) 'pcs_no_check.txt'
function Show-Note($t) { $script:notes += $t }
function Start-Check { $script:asks++; if ($script:web) { return [Threading.Tasks.Task]::FromResult([string]$script:web) }; return [Threading.Tasks.Task]::FromException([Exception]'offline') }
$old = '{"version":"5.1","sha256":"' + 'a' * 64 + '"}'; $new = $old -replace '5\.1', '5.2'
$bad = 0
function Check([string]$name, $web, [bool]$click, [bool]$game, [bool]$off, [bool]$due, $known, [int]$asks, [string]$note) {
    $script:web = $web; $script:checkAsked = $click; $script:game = $(if ($game) { @{} }); $script:checkNext = if ($due) { [datetime]::MinValue } else { (Get-Date).AddHours(5) }
    if ($off) { [IO.File]::WriteAllText($noCheckFile, 'x') } else { Remove-Item -LiteralPath $noCheckFile }
    $script:newer = $known; $script:notes = @(); $script:asks = 0; $script:checkTask = $null; $script:offered = 'x'
    foreach ($i in 1..4) { Watch-Version }
    $ok = $script:asks -eq $asks -and "$($script:notes)" -like $note -and -not $script:checkAsked -and (-not $click -or -not $web -or $script:offered -eq '')
    "{0}: {1} -> '{2}'" -f $(if ($ok) { 'ok  ' } else { $script:bad++; 'FAIL' }), $name, "$($script:notes)"
}
Check 'one click, nothing new' $old $true $false $false $false $null 1 'You have the newest version (5.1)'
Check 'one click, a new one' $new $true $false $false $false $null 1 'Version 5.2 is ready*'
Check 'clicked again, it still says so' $new $true $false $false $false @{ Version = '5.2' } 1 'Version 5.2 is ready*'
Check 'one click without internet' $null $true $false $false $false $null 1 "Couldn't reach*"
Check 'a click works with the daily check off' $new $true $false $true $false $null 1 'Version 5.2 is ready*'
Check 'a click works during a game' $old $true $true $false $false $null 1 'You have the newest*'
Check 'the daily check, nothing new' $old $false $false $false $true $null 1 ''
Check 'the daily check, a new one' $new $false $false $false $true $null 1 'Version 5.2 is ready*'
Check 'the daily check is off' $new $false $false $true $true $null 0 ''
Check 'not during a game' $new $false $true $false $true $null 0 ''
Check 'not twice a day' $new $false $false $false $false $null 0 ''
# Plugging in the cable
function Plug([string]$name, [int]$ago, [bool]$off, [int]$want) {
    $script:web = $new; $script:checkAsked = $false; $script:game = $null; $script:newer = $null; $script:notes = @(); $script:asks = 0; $script:checkTask = $null
    $script:checkNext = (Get-Date).AddHours(20); $script:checkedAt = (Get-Date).AddSeconds(-$ago)
    if ($off) { [IO.File]::WriteAllText($noCheckFile, 'x') } else { Remove-Item -LiteralPath $noCheckFile }
    Request-Check; foreach ($i in 1..4) { Watch-Version }; Request-Check; foreach ($i in 1..4) { Watch-Version }
    "{0}: {1} -> asked {2} times" -f $(if ($script:asks -eq $want) { 'ok  ' } else { $script:bad++; 'FAIL' }), $name, $script:asks
}
Plug 'plugged in twice in a row, it asks once' 3600 $false 1
Plug 'a loose cable does not ask over and over' 10 $false 0
Plug 'plugged in with the check off' 3600 $true 0
Remove-Item -LiteralPath $noCheckFile

# Installing while newer versions come out
$a = $code.IndexOf('# Downloads the newest version and checks it'); $b = $code.IndexOf('# Downloads the new version, checks it, and hands', $a)
. ([scriptblock]::Create($code.Substring($a, $b - $a)))
function Pause-For { $script:waits++ }; function Write-Log { }
function Sum($t) { (([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::ASCII.GetBytes($t)))) -replace '-', '').ToLower() }
function Get-Text { return '{"version":"' + $script:says + '","sha256":"' + (Sum "zip $($script:says)") + '"}' }
function Get-File($name, $to) { $script:gets++; [IO.File]::WriteAllText($to, "zip $(if ($script:gets -ge $script:right) { $script:says } else { '5.1' })") }
$zip = Join-Path ([IO.Path]::GetTempPath()) 'pcs_test.zip'
function Try-It($name, $says, $right, $want, $waits) {
    $script:says = $says; $script:right = $right; $script:gets = 0; $script:waits = 0; $script:newer = @{ Version = '5.2'; Sha256 = Sum 'zip 5.2' }
    $got = try { (Get-Download $zip).Version } catch { 'refused' }
    $ok = $got -eq $want -and $script:waits -eq $waits -and ($want -eq 'refused' -or $script:newer.Version -eq $want)
    "{0}: {1} -> {2}" -f $(if ($ok) { 'ok  ' } else { $script:bad++; 'FAIL' }), $name, $got
}
Try-It 'the version it knew about' '5.2' 1 '5.2' 0
Try-It 'an even newer one came out in the meantime' '5.3' 1 '5.3' 0
Try-It 'GitHub still hands out the old file at first' '5.3' 3 '5.3' 2
Try-It 'a file that never matches is refused' '5.3' 99 'refused' 3
Remove-Item -LiteralPath $zip

# The list of files for the update screen
$a = $code.IndexOf('function Send-Parts('); $b = $code.IndexOf('# Looks for a new version from Flippy', $a)
. ([scriptblock]::Create($code.Substring($a, $b - $a)))
function Send-Line($link, $body) { $script:lines += $body }
$partsFiles = @{ Flipper = Join-Path $PSScriptRoot '../Files/pc_scanner_parts.txt'; Cardputer = Join-Path $PSScriptRoot '../Files/pc_scanner_card_parts.txt' }; $script:app = $null
function Get-Kind { if ($script:app) { 'Cardputer' } else { 'Flipper' } }
$doneFile = Join-Path ([IO.Path]::GetTempPath()) 'pcs_installed.txt'
[IO.File]::WriteAllText($doneFile, "PC program`r`nBeamNG mod`r`n"); $script:lines = @(); Send-Parts 1; $n = $script:lines.Count
$ok = $n -gt 8 -and $n -le 20 -and $script:lines[0] -eq "U,0,$n,PC program,0,0" -and $script:lines[1] -eq "U,1,$n,BeamNG mod,0,0" -and @($script:lines -match '^U,\d+,\d+,(?:[\w.]+,\d+,\d+|PC program,0,0|BeamNG mod,0,0)$').Count -eq $n -and -not (Test-Path -LiteralPath $doneFile)
"{0}: the list of files goes along -> {1} lines" -f $(if ($ok) { 'ok  ' } else { $bad++; 'FAIL' }), $n
$script:lines = @(); Send-Parts 1; $ok = $script:lines.Count -eq $n - 2
"{0}: what was done on the PC is only told once -> {1} lines" -f $(if ($ok) { 'ok  ' } else { $bad++; 'FAIL' }), $script:lines.Count
# The Cardputer has its own files, and the app before 8.6 has room for 24
foreach ($t in @('8.6', 31), @('8.5', 24)) {
    $script:app = @{ Api = 900; Version = $t[0] }; [IO.File]::WriteAllText($doneFile, "PC program`r`nBeamNG mod`r`nZomboid mod`r`n"); $script:lines = @(); Send-Parts 1; $n = $script:lines.Count
    $ok = $n -eq $t[1] -and $script:lines[2] -eq "U,2,$n,Zomboid mod,0,0" -and @($script:lines -match 'app_main\.c').Count -eq 1 -and @($script:lines -match 'font\.h').Count -eq 1 -and -not @($script:lines -match 'ble_serial').Count
    "{0}: the Cardputer's own files, version {1} -> {2} lines" -f $(if ($ok) { 'ok  ' } else { $bad++; 'FAIL' }), $t[0], $n
}
if ($bad) { exit 1 }
