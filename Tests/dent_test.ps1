# Checks the line about how damaged the car is, which cracks the screen. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
foreach ($f in 'Read-Extra', 'Get-DentLine', 'Read-Blaze', 'Get-BlazeLine') { $a = $code.IndexOf("function $f"); . ([scriptblock]::Create($code.Substring($a, $code.IndexOf("`n}", $a) + 2 - $a))) }
$bad = 0
$script:trip = @{ Cars = @{}; Seen = @{}; Resets = 0; Crashes = 0; Jump = 0; LastId = ''; CrashAt = [datetime]::MinValue }
function Check($name, $ok, $got) { "{0}: {1} -> {2}" -f $(if ($ok) { 'ok  ' } else { $script:bad++; 'FAIL' }), $name, $got }
$script:dent = $script:dentSent = $script:dentMark = ''; $script:dentLife = 5; $script:dentWhen = [datetime]::MinValue
Check 'nothing before the mod says something' ($null -eq (Get-DentLine)) ''
function Say([string]$id, [int]$damage, [int]$resets) { Read-Extra "PCSCANNER|2|$id|Covet|0|0|$damage|$resets|0|0|7000"; Get-DentLine }
$l = Say 1 0 0; Check 'a new car' ($l -eq 'w,0,6') $l
$l = Say 1 0 0; Check 'not the same thing twice' ($null -eq $l) "'$l'"
$l = Say 1 4210 0; Check 'damage goes right away' ($l -eq 'w,4210,6') $l
$script:dentWhen = (Get-Date).AddSeconds(-6); $l = Say 1 4210 0; Check 'and again after a while, in case it got lost' ($l -eq 'w,4210,6') $l
$l = Say 1 0 1; Check 'a reset' ($l -eq 'w,0,7') $l
$l = Say 1 0 2; Check 'every reset counts' ($l -eq 'w,0,8') $l
$l = Say 9 700 2; Check 'another car' ($l -eq 'w,700,9') $l
# Fire, water, explosions and broken engines
$script:blaze = @{ Id = ''; Booms = 0; Pops = 0; AllBooms = 0; AllPops = 0; Line = ''; Sent = ''; When = [datetime]::MinValue; Heard = [datetime]::MinValue }
Check 'no fire yet' ($null -eq (Get-BlazeLine)) ''
function Burn([string]$text) { if ($text -match '^PCSCANFIRE\|(\d{1,9})((\|\d{1,6}){6})$') { Read-Blaze $Matches[1] $Matches[2].Substring(1).Split('|') }; Get-BlazeLine }
$l = Burn 'PCSCANFIRE|7|0|0|3|2|35|5'; Check 'what happened before does not count' ($l -eq 'f,0,0,0,0,35,5') $l
$l = Burn 'PCSCANFIRE|7|0|0|3|2|35|5'; Check 'not twice' ($null -eq $l) "'$l'"
$l = Burn 'PCSCANFIRE|7|40|0|3|3|35|5'; Check 'the engine breaks and burns' ($l -eq 'f,40,0,0,1,35,5') $l
$l = Burn 'PCSCANFIRE|7|90|0|4|3|35|5'; Check 'it explodes' ($l -eq 'f,90,0,1,1,35,5') $l
$l = Burn 'PCSCANFIRE|9|0|55|9|9|35|5'; Check 'another car' ($l -eq 'f,0,55,1,1,35,5') $l
$l = Burn 'PCSCANFIRE|9|0|55|0|0|35|5'; Check 'loaded again' ($null -eq $l) "'$l'"
$l = Burn 'PCSCANFIRE|9|0|55|1|0|35|5'; Check 'and explodes' ($l -eq 'f,0,55,2,1,35,5') $l
$script:blaze.When = (Get-Date).AddSeconds(-2); $l = Get-BlazeLine; Check 'again after a second' ($l -eq 'f,0,55,2,1,35,5') $l
$script:blaze.Heard = (Get-Date).AddSeconds(-5); $l = Get-BlazeLine; Check 'nothing once the game stops' ($null -eq $l) "'$l'"

# The app that comes along has to be the one that gets offered, or nobody's app is ever updated
$bytes = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes((Join-Path $PSScriptRoot '../Files/pc_scanner_momentum.fap')))
$has = [regex]::Match($bytes, 'PCSCAN3 %u (\d+\.\d+)').Groups[1].Value; $offers = [regex]::Match($code, "(?m)^\`$appVersion = '([\d.]+)'").Groups[1].Value
Check 'it offers the app that it comes with' ($has -and $has -eq $offers) "$has and $offers"
exit [int]($bad -gt 0)
