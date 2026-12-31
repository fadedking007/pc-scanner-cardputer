# Installs, updates and removes the PC part in a made-up folder. Works on Linux too.
$ErrorActionPreference = 'Stop'
$temp = Join-Path ([IO.Path]::GetTempPath()) 'pcs_installer_test'; if (Test-Path $temp) { Remove-Item $temp -Recurse -Force }; [void](New-Item -ItemType Directory $temp)
$env:LOCALAPPDATA = $temp; $env:ProgramFiles = Join-Path $temp 'none'; $env:SystemRoot = $temp
$files = (Resolve-Path (Join-Path $PSScriptRoot '../Files')).Path
$bad = 0
function Check([string]$name, [bool]$ok) { if (-not $ok) { $script:bad++ }; "{0}: installer, {1}" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name }
$code = [IO.File]::ReadAllText("$files/Installer.ps1").Replace("`$here = `$PSScriptRoot", "`$here = '$files'").Replace('Temps\*', 'Temps/*').Replace('BeamNG\BeamNG.drive\current', 'BeamNG/BeamNG.drive/current').Replace('mods\pc_scanner_dash.zip', 'mods/pc_scanner_dash.zip')
$fake = {
    function Get-Shortcuts { }
    function Stop-Scanner { $script:stopped++ }
    function Start-Process { $script:started++ }
    function Get-Process { }
}
function Run([hashtable]$how) { . ([scriptblock]::Create($code)) @how; . $fake; Start-Installer 6>&1 | Out-String }
$dir = Join-Path $temp 'PC Scanner'; $mods = Join-Path $temp 'BeamNG/BeamNG.drive/current/mods'
$said = Run @{ Pc = $true; BeamNG = $true }
Check 'without BeamNG it skips the mod' ($said -match 'SKIPPED\s+BeamNG mod')
Check 'nothing failed' ($said -notmatch 'FAILED')
[void](New-Item -ItemType Directory -Force $mods)
$said = Run @{ Pc = $true; BeamNG = $true }
foreach ($n in 'PC_Scanner.ps1', 'pc_scanner_cardputer.bin', 'pc_scanner_momentum.fap', 'pc_scanner_parts.txt', 'pc_scanner_card_parts.txt', 'Temps/PC Scanner Temps.exe') { Check "$n is there" (Test-Path (Join-Path $dir $n)) }
Check 'the mod is there' (Test-Path "$mods/pc_scanner_dash.zip")
[IO.File]::WriteAllText("$dir/pc_scanner_cardputer.bin", 'old'); [IO.File]::WriteAllText("$dir/BeamNG_drives.txt", 'mine'); Remove-Item "$mods/pc_scanner_dash.zip"
$said = Run @{ Pc = $true; BeamNG = $true; Update = $true }
Check 'an update brings the new Cardputer app' ((Get-Item "$dir/pc_scanner_cardputer.bin").Length -eq (Get-Item "$files/pc_scanner_cardputer.bin").Length)
Check "an update leaves out a mod you removed" (-not (Test-Path "$mods/pc_scanner_dash.zip"))
$said = Run @{ Remove = $true; Pc = $true; BeamNG = $true }
Check 'removing leaves only your drives' (@(Get-ChildItem $dir -Force).Count -eq 1 -and (Test-Path "$dir/BeamNG_drives.txt"))
Check 'removing says what stays on the Cardputer' ($said -match 'still on the Cardputer')
Remove-Item $temp -Recurse -Force
if ($bad) { exit 1 }
