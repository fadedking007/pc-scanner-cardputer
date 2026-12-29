# Checks how the PC program finds a Cardputer next to a Flipper. The device lists are made up. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
function Get-Part([string]$from, [string]$to) { $a = $code.IndexOf($from); $b = $code.IndexOf($to, $a); if ($a -lt 0 -or $b -lt 0) { throw "can't find: $from" }; return $code.Substring($a, $b - $a) }
. ([scriptblock]::Create((Get-Part 'function Find-Flipper {' '# ---------- USB')))
. ([scriptblock]::Create((Get-Part '$appBuilds = @{' 'function Show-Note')))
. ([scriptblock]::Create((Get-Part 'function Read-App(' '# Does whatever part of an update')))
. ([scriptblock]::Create((Get-Part 'function Get-ClockLine' '# ---------- main loop')))
. ([scriptblock]::Create((Get-Part 'function Pack(' 'function Clean(')))
$script:bad = 0
function Check([string]$name, [bool]$ok) { if (-not $ok) { $script:bad++ }; "{0}: {1}" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name }
function Get-CimInstance($class, $Filter) { $id = [regex]::Match($Filter, 'VID_\w+&PID_\w+').Value; $script:all | Where-Object { $_.DeviceID -match $id } }
function D($id, $name) { [pscustomobject]@{ DeviceID = "USB\$id\1"; Name = $name; Status = 'OK' } }
$app = @((D 'VID_0483&PID_5740&MI_00' 'USB Serial Device (COM7)'), (D 'VID_0483&PID_5740&MI_02' 'USB Serial Device (COM8)'))
$closed = @(, (D 'VID_0483&PID_5740' 'USB Serial Device (COM7)'))
$card = @((D 'VID_303A&PID_1001' 'USB Composite Device'), (D 'VID_303A&PID_1001&MI_02' 'USB JTAG/serial debug unit'), (D 'VID_303A&PID_1001&MI_00' 'USB Serial Device (COM5)'))
$script:all = @(); $script:note = 'x'; Check 'nothing there' ($null -eq (Find-Flipper) -and $script:note -eq 'x')
$script:all = $app; Check 'only the Flipper' ((Find-Flipper) -eq 'COM8')
$script:all = $closed; Check 'the Flipper without the app' ($null -eq (Find-Flipper) -and $script:note -match 'open PC Scanner')
$script:all = $card; Check 'only the Cardputer' ((Find-Flipper) -eq 'COM5')
$script:all = $card + $app; Check 'both: the Flipper wins' ((Find-Flipper) -eq 'COM8')
$script:all = $closed + $card; Check 'both, but the app is closed: the Cardputer' ((Find-Flipper) -eq 'COM5')
Check 'its kind is a Flipper until it says more' ((Get-Kind) -eq 'Flipper')
Read-App "PCSCAN3 900 6.6 map1`r`n"; Check 'its kind is a Cardputer' ((Get-Kind) -eq 'Cardputer' -and $script:mapWant -eq 1)
Check 'it has its own update file' ($appBuilds[900] -eq 'pc_scanner_cardputer.bin')
Check 'the clock line looks right' ((Get-ClockLine) -match '^t,1[789]\d{8}$')
if ($script:bad) { exit 1 }
