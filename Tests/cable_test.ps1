# Runs the PC program's real main loop with a pretend cable and pretend Bluetooth, and checks that it
# uses the cable whenever it can and Bluetooth when it can't. Works on Linux too.
$ErrorActionPreference = 'Stop'
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
function Get-Part([string]$from, [string]$to) {
    $a = $code.IndexOf($from); $b = $code.IndexOf($to, $a)
    if ($a -lt 0 -or $b -lt 0) { throw "can't find: $from" }
    return $code.Substring($a, $b - $a)
}
$loop = Get-Part "`$port = `$null        # USB connection" '} finally {'
$loop += '} finally { }'
$cable = Get-Part 'function Get-Ports' '# ---------- Bluetooth ----------'

$script:clock = [Diagnostics.Stopwatch]::StartNew()
$script:log = New-Object 'System.Collections.Generic.List[string]'
$script:bleOpen = 0; $script:gap = 0; $script:lastSent = 0; $script:asks = 0; $script:onUsb = 0; $script:onBle = 0
function Write-Log($t) { $script:log.Add("$t") }
function At { $script:clock.ElapsedMilliseconds / 1000.0 }
function Mark { $n = At; if ($script:lastSent) { $script:gap = [math]::Max($script:gap, $n - $script:lastSent) }; $script:lastSent = $n }
function Pause-For([int]$ms) { [Threading.Thread]::Sleep($ms); if ((At) -ge $script:end) { $script:stop = $true } }
function State { $s = ''; foreach ($p in $script:plan) { if ((At) -ge $p[0]) { $s = $p[1] } }; return $s }
function New-Port {
    $p = [pscustomobject]@{ PortName = 'COM9'; BytesToRead = 0 }
    $p | Add-Member ScriptMethod Write { param($x) if ((State) -notmatch 'cable') { throw 'The port is closed.' }; $this.BytesToRead = 9; $script:onUsb++; Mark }
    $p | Add-Member ScriptMethod ReadExisting { $this.BytesToRead = 0; 'PCSCAN3 87 3.4' }
    $p | Add-Member ScriptMethod Dispose { }
    return $p
}
function Connect-Usb { $script:asks++; if ((State) -match 'cable') { return New-Port }; return $null }
function Connect-Ble {
    if ((State) -notmatch 'air') { return $null }
    $script:bleOpen++
    $d = [pscustomobject]@{}; $d | Add-Member ScriptMethod Dispose { $script:bleOpen-- }
    $n = [pscustomobject]@{}; $n | Add-Member ScriptMethod Dispose { }
    return @{ Service = $d; Device = $n; Output = $null }
}
function Send-Ble($b, $line) { if (-not $script:bleOpen) { throw 'sent on closed Bluetooth' }; if ((State) -notmatch 'air') { throw 'Unreachable' }; $script:onBle++; Mark }
function Read-Ble { 'PCSCAN3 87 3.4' }
function Pack($b) { "$b`n" }; function Int($v) { 1 }; function Clean($t, $n) { "$t" }; function Read-All { @{ Cpu = 1 } }
foreach ($f in 'Get-IdleLine', 'Get-TempLine', 'Get-GpuLine', 'Set-GpuLast', 'Watch-Game', 'Watch-Version', 'Set-IconText', 'Set-LinkFile', 'Request-Check', 'Stop-Worker', 'Stop-Nvidia', 'Update-Gauge', 'Add-GameReading', 'Get-GameLines', 'Get-Kind', 'Read-App', 'Do-Fix', 'Send-Mail', 'Step-Update', 'Show', 'Set-Quiet', 'Send-Driving', 'Test-Zomboid', 'Send-Zomboid', 'Get-ZombGoodbye') {
    Set-Item "function:$f" { }
}
. ([scriptblock]::Create($cable))
# The one thing here that has to be faked: which ports Windows can see
function Get-Ports { if ((State) -match 'cable|dead') { 'COM8 COM9' } else { '' } }
$None = -1; $order = @('Cpu'); $cs = @{ Name = 'x' }; $cpuInfo = $cs; $card = $cs
$env:LOCALAPPDATA = [IO.Path]::GetTempPath()

$ErrorActionPreference = "SilentlyContinue"
$bad = 0
function Test-Plan([string]$name, $plan, [double]$seconds, [string]$expect, [double]$maxGap) {
    $script:plan = $plan; $script:end = $seconds; $script:stop = $false; $script:clock.Restart(); $script:log.Clear()
    $script:bleOpen = 0; $script:gap = 0; $script:lastSent = 0; $script:asks = 0; $script:onUsb = 0; $script:onBle = 0
    $script:game = @{}; $script:gauge = $null
    . ([scriptblock]::Create($loop)) 6> $null
    $path = ($script:log | ForEach-Object { if ($_ -match 'switching') { 'switch' } elseif ($_ -match 'connected by USB') { 'usb' } elseif ($_ -match 'connected by Bluetooth') { 'air' } elseif ($_ -match 'disconnected') { 'lost' } }) -join ' '
    $ok = $path -eq $expect -and $script:gap -le $maxGap
    "{0}: {1} -> {2} (longest gap {3:n1} s, asked the cable {4} times)" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name, $path, $script:gap, $script:asks
    if (-not $ok) { $script:bad++; "      expected: $expect"; $script:log | ForEach-Object { "      $_" } }
}
Test-Plan 'plug the cable in while on Bluetooth' @(@(0, 'air'), @(4, 'air cable')) 10 'air switch' 1.6
Test-Plan 'pull the cable out' @(@(0, 'air cable'), @(4, 'air')) 10 'usb lost air' 3
Test-Plan 'in, out and in again' @(@(0, 'air'), @(3, 'air cable'), @(8, 'air'), @(13, 'air cable')) 19 'air switch lost air switch' 3
Test-Plan 'a port that never answers stays on Bluetooth' @(@(0, 'air'), @(3, 'air dead')) 16 'air' 1.6
Test-Plan 'Bluetooth only' @(, @(0, 'air')) 6 'air' 1.6
Test-Plan 'cable only' @(, @(0, 'cable')) 6 'usb' 1.6
if ($bad) { exit 1 }
