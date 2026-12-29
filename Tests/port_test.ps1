# Checks what the PC program does when something already has the BeamNG port. Windows' list of programs
# is faked, but the port is a real one. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
$a = $code.IndexOf('# Windows hands copies of open connections'); $b = $code.IndexOf('# Turns one OutGauge message', $a)
$code = $code.Substring($a, $b - $a) -replace '4444', '44441'
$ErrorActionPreference = 'SilentlyContinue'
$ours = 'nvidia-smi.exe --query-gpu=utilization.gpu,temperature.gpu,power.draw,memory.used,memory.total,fan.speed --format=csv,noheader,nounits --id=0 --loop=1'
$early = [datetime]'2026-01-01'; $late = [datetime]'2026-01-02'
function Write-Log($t) { $script:log += "$t" }
function Pause-For { }; function Stop-Worker { }; function Test-BeamNG { $script:playing }
function Get-CimInstance($class, $Filter) {
    if ($Filter -match "Name='nvidia-smi.exe'") { return $script:procs | Where-Object { $_.CommandLine -and $_.ProcessId -notin $script:killed } }
    $id = [int]($Filter -replace '\D', ''); $script:procs | Where-Object { $_.ProcessId -eq $id }
}
function Stop-Process($Id, [switch]$Force) { $script:killed += $Id; if ($Id -eq $script:holder) { $script:held.Close() } }
function Get-NetUDPEndpoint { [pscustomobject]@{ OwningProcess = 999999 } }
. ([scriptblock]::Create($code))
$bad = 0
function Check([string]$name, $procs, [int]$holder, [string]$killed, [bool]$listening) {
    $script:log = @(); $script:killed = @(); $script:procs = $procs; $script:holder = $holder; $script:playing = $true
    $script:gauge = $null; $script:gaugeBusy = $false; $script:gaugeRetry = [datetime]::MinValue
    $script:held = if ($holder) { New-Object Net.Sockets.UdpClient (New-Object Net.IPEndPoint ([Net.IPAddress]::Loopback), 44441) }
    Update-Gauge
    $ok = ("$($script:killed)" -eq $killed) -and ([bool]$script:gauge -eq $listening) -and ($script:gaugeBusy -ne $listening)
    "{0}: {1} (stopped '{2}', listening {3})" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name, "$($script:killed)", [bool]$script:gauge
    if (-not $ok) { $script:bad++; $script:log }
    $script:playing = $false; Update-Gauge; if ($script:held) { $script:held.Close() }
}
function P($id, $parent, $line, $when) { [pscustomobject]@{ ProcessId = $id; ParentProcessId = $parent; CommandLine = $line; CreationDate = $when } }
Check 'the port is free' @() 0 '' $true
Check 'a leftover helper has it' @(, (P 50 40 $ours $late)) 50 '50' $true
Check 'the number of its old parent is used again' @((P 50 40 $ours $early), (P 40 1 $null $late)) 50 '50' $true
Check 'another dashboard has it, so nothing is stopped' @() 60 '' $false
Check "someone else's nvidia-smi is left alone" @(, (P 50 40 'nvidia-smi.exe --loop=1' $late)) 60 '' $false
Check 'a helper that is still in use is left alone' @((P 50 40 $ours $late), (P 40 1 $null $early)) 60 '' $false
Check 'our own helper is left alone' @(, (P 50 $PID $ours $late)) 60 '' $false
if ($bad) { exit 1 }
