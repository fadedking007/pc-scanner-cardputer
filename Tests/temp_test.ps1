# Checks how temperatures are found and read, without Windows or any of the programs. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
$a = $code.IndexOf('function Pick-Temp('); $b = $code.IndexOf('$script:slow = @{}', $a)
. ([scriptblock]::Create($code.Substring($a, $b - $a)))
$a = $code.IndexOf('# CPU temperature: a sensor program'); $b = $code.IndexOf('if ($null -eq $r.GpuTemp -and', $a)
$step = [scriptblock]::Create($code.Substring($a, $b - $a) + "`n`$r.CpuTemp")
$ErrorActionPreference = 'SilentlyContinue'; $bad = 0; $cs = @{ Manufacturer = 'ASUS' }
function Get-Process { $script:open | ForEach-Object { [pscustomobject]@{ ProcessName = $_ } } }
function Read-Shared([string[]]$names) { foreach ($n in $names) { if ($script:shared.ContainsKey($n)) { return , $script:shared[$n] } } }
function Get-CimInstance { param($ClassName, $Namespace, $Filter) if ($Namespace) { return $script:wmi[$Namespace] }; $script:zonesNow.GetEnumerator() | ForEach-Object { [pscustomobject]@{ Name = $_.Key; HighPrecisionTemperature = ($_.Value + 273.15) * 10 } } }
function Invoke-RestMethod { if ($script:web) { return $script:web | ConvertFrom-Json } throw 'nobody there' }
function Reset { $zoneSeen.Clear(); $script:monitor = $null; $script:monitorCheck = 0; $script:tempFound = @(0) * 9; $script:open = @(); $script:shared = @{}; $script:wmi = @{}; $script:web = $null; $script:zonesNow = @{ TZ = 28 } }
function Now([int]$cpu) { $r = @{ Cpu = $cpu }; $t = . $step; $script:m = $m; if ($null -eq $t) { '-' } else { [math]::Round($t, 1) } }
function Run($list) { $out = foreach ($x in $list) { $script:zonesNow = $x[1]; Now $x[0] }; return , @($out) }
function Check($name, $got, $want) { $ok = "$got" -eq "$want"; if (-not $ok) { $script:bad++ }; "{0}: {1} -> {2}" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name, "$got" }
function Put($b, $at, $v) { if ($v -is [string]) { $v = [Text.Encoding]::GetEncoding(28591).GetBytes($v) } elseif ($v -isnot [byte[]]) { $v = [BitConverter]::GetBytes($v) }; [Array]::Copy($v, 0, $b, $at, $v.Length) }

# --- Windows' own sensor
Reset
Check 'stuck at 28 all day' (Run (1..5 | ForEach-Object { , @(($_ * 15), @{ TZ = 28 }) })) '- - - - -'
Check 'the log says why' $script:tempFrom 'not available, the one Windows has never changes'
Reset; Check 'a real one shows up as soon as it moves' (Run (@(, @(8, @{ TZ = 60 })) + @(, @(5, @{ TZ = 53 })) + @(, @(5, @{ TZ = 53 })))) '- 53 53'
Reset; $slow = Run (@(, @(5, @{ TZ = 28 })) + @(, @(5, @{ TZ = 29 })) + @(1..11 | ForEach-Object { , @(90, @{ TZ = 29 }) }) + @(, @(3, @{ TZ = 29 })))
Check 'one that drifts but stays cool under load goes away' "$($slow[1]) $($slow[-2]) $($slow[-1])" '29 - -'
Reset; Check 'the fake one does not hide the real one' (Run (@(, @(8, @{ A = 28; B = 60 })) + @(, @(70, @{ A = 28; B = 75 })))) '- 75'

# --- LibreHardwareMonitor, old and new
foreach ($deg in [string][char]0xB0, ([string][char]0xC2 + [char]0xB0), '') {
    Reset; $script:open = 'LibreHardwareMonitor'
    $script:web = '{"Text":"PC","Children":[{"Text":"CPU Package","Value":"61.0 ' + $deg + 'C","Children":[]},{"Text":"CPU Package","Value":"45.2 W","Children":[]},{"Text":"GPU Core","Value":"47.0 ' + $deg + 'C","Children":[]}]}'
    Check "LibreHardwareMonitor's web server, degree sign of $($deg.Length)" "$(Now 8) $($m.Gpu) $($script:tempFrom)" '61 47 LibreHardware'
}
Reset; $script:open = 'LibreHardwareMonitor'; $script:wmi['root/LibreHardwareMonitor'] = [pscustomobject]@{ Name = 'CPU Package'; Value = 58.5 }
Check 'an older LibreHardwareMonitor' (Now 8) '58.5'

# --- HWiNFO
function HWiNFO($rows, $size = 316, $sign = 'HWiS') {
    $b = New-Object byte[] (400 + $size * $rows.Count); Put $b 0 $sign; Put $b 32 ([uint32]400); Put $b 36 ([uint32]$size); Put $b 40 ([uint32]$rows.Count)
    for ($i = 0; $i -lt $rows.Count; $i++) { $at = 400 + $i * $size; Put $b $at ([uint32]$rows[$i][0]); Put $b ($at + 12) $rows[$i][1]; Put $b ($at + 268) $rows[$i][2]; Put $b ($at + 284) ([double]$rows[$i][3]) }
    return , $b
}
$c = [string][char]0xB0 + 'C'; $f = [string][char]0xB0 + 'F'
$rows = @(@(3, 'CPU Fan', 'RPM', 60), @(1, 'CPU Socket', $c, 35), @(1, 'Core 0', $c, 66), @(1, 'CPU Package', $c, 71.5), @(1, 'GPU Temperature', $c, 44))
foreach ($size in 316, 460) { Reset; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO $rows $size; Check "HWiNFO, $size bytes a row" "$(Now 8) $($m.Gpu) $($script:tempFrom)" '71.5 44 HWiNFO' }
Reset; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO @(, @(1, 'CPU (Tctl/Tdie)', $f, 158)); Check 'HWiNFO on a Ryzen, in Fahrenheit' (Now 8) '70'
Reset; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO $rows 316 'DEAD'; Check 'HWiNFO after its 12 hours are up' "$(Now 8) $($script:tempFound[1])" '- 2'
Check 'and there is a tip for it' ((Get-TempTip) -like '*Shared Memory Support*') 'True'

# --- Core Temp
function CoreTemp($temps, [byte]$fahr, [byte]$delta) { $b = New-Object byte[] 4740; Put $b 1024 ([uint32]100); Put $b 1536 ([uint32]$temps.Count); Put $b 1540 ([uint32]1); for ($i = 0; $i -lt $temps.Count; $i++) { Put $b (1544 + 4 * $i) ([single]$temps[$i]) }; $b[2684] = $fahr; $b[2685] = $delta; return , $b }
Reset; $script:open = 'Core Temp'; $script:shared['CoreTempMappingObjectEx'] = CoreTemp @(50, 63, 58) 0 0; Check 'Core Temp gives the hottest core' "$(Now 8) $($script:tempFrom)" '63 Core Temp'
Reset; $script:open = 'Core Temp'; $script:shared['CoreTempMappingObjectEx'] = CoreTemp @(50, 37, 42) 0 1; Check 'Core Temp, counting down from the limit' (Now 8) '63'
Reset; $script:open = 'Core Temp'; $script:shared['CoreTempMappingObjectEx'] = CoreTemp @(122, 140) 1 0; Check 'Core Temp in Fahrenheit' (Now 8) '60'

# --- MSI Afterburner
function Afterburner($rows, $sign = 0x4D41484D) { $b = New-Object byte[] (32 + 1324 * $rows.Count); Put $b 0 ([uint32]$sign); Put $b 8 ([uint32]32); Put $b 12 ([uint32]$rows.Count); Put $b 16 ([uint32]1324); for ($i = 0; $i -lt $rows.Count; $i++) { $at = 32 + $i * 1324; Put $b $at $rows[$i][0]; Put $b ($at + 260) $rows[$i][1]; Put $b ($at + 1300) ([single]$rows[$i][2]) }; return , $b }
Reset; $script:open = 'MSIAfterburner'; $script:shared['MAHMSharedMemory'] = Afterburner @(@('GPU temperature', $c, 52), @('GPU usage', '%', 40), @('CPU1 temperature', $c, 60), @('CPU temperature', $c, 68)); Check 'MSI Afterburner' "$(Now 8) $($m.Gpu) $($script:tempFrom)" '68 52 Afterburner'
Reset; $script:open = 'MSIAfterburner'; $script:shared['MAHMSharedMemory'] = Afterburner @(@('GPU temperature', $c, 52), @('CPU temperature', $c, [single]::MaxValue)); Check 'Afterburner without the CPU' "$(Now 8) $($script:tempFound[3])" '- 2'
Reset; $script:open = 'MSIAfterburner'; $script:shared['MAHMSharedMemory'] = Afterburner @(, @('CPU temperature', $c, 68)) 0xDEAD; Check 'Afterburner while it closes' (Now 8) '-'

Reset; $script:open = 'MSIAfterburner'; $script:shared['MAHMSharedMemory'] = Afterburner @(, @('GPU temperature', $c, 52)); $x = "$(Now 8) $($m.Gpu)"; $script:open = 'MSIAfterburner', 'Core Temp'; $script:shared['CoreTempMappingObjectEx'] = CoreTemp @(, 63) 0 0; foreach ($i in 1..40) { $y = Now 8 }; Check 'only the graphics card at first, then the CPU too' "$x $y" '- 52 63'

# --- AIDA64 and GPU-Z
Reset; $script:open = 'aida64'; $script:shared['AIDA64_SensorValues'] = [Text.Encoding]::ASCII.GetBytes("<sys><id>SCPUUTI</id><label>CPU Utilization</label><value>99</value></sys><temp><id>TMOBO</id><label>Motherboard</label><value>33</value></temp><temp><id>TCPU</id><label>CPU</label><value>41</value></temp><temp><id>TCPUPKG</id><label>CPU Package</label><value>64</value></temp><volt><id>VCPU</id><label>CPU Core</label><value>1.2</value></volt>`0`0`0"); Check 'AIDA64' "$(Now 8) $($script:tempFrom)" '64 AIDA64'
Reset; $b = New-Object byte[] (131084 + 128 * 540); $u = [Text.Encoding]::Unicode; foreach ($x in @(0, 'GPU Temperature', 45.0), @(1, 'CPU Temperature', 57.0)) { $at = 131084 + $x[0] * 540; Put $b $at $u.GetBytes($x[1]); Put $b ($at + 512) $u.GetBytes($c); Put $b ($at + 532) ([double]$x[2]) }
$script:open = 'GPU-Z.2.60.0'; $script:shared['GPUZShMem'] = $b; Check 'GPU-Z' "$(Now 8) $($m.Gpu) $($script:tempFrom)" '57 45 GPU-Z'

# --- HP and Dell
Reset; $cs.Manufacturer = 'HP'; $script:wmi['root/HP/InstrumentedBIOS'] = @([pscustomobject]@{ Name = 'Chassis Temperature'; BaseUnits = 2; CurrentReading = 30; UnitModifier = 0 }, [pscustomobject]@{ Name = 'CPU Temperature'; BaseUnits = 2; CurrentReading = 62; UnitModifier = 0 }, [pscustomobject]@{ Name = 'CPU Fan Speed'; BaseUnits = 19; CurrentReading = 900; UnitModifier = 0 }); Check 'HP' "$(Now 8) $($script:tempFrom)" '62 HP or Dell'
Reset; $cs.Manufacturer = 'Dell Inc.'; $script:wmi['root/dcim/sysman'] = [pscustomobject]@{ ElementName = 'CPU Temperature Sensor'; BaseUnits = 2; CurrentReading = 590; UnitModifier = -1 }; Check 'Dell' (Now 8) '59'; $cs.Manufacturer = 'ASUS'

# --- PC Scanner Temps, its own app
function Own($cpu, $gpu, $old = 0, $end = 7) { $b = New-Object byte[] 32768; $t = [Text.Encoding]::UTF8.GetBytes("PCST1 7`n$([long]([datetime]::UtcNow - [datetime]'1970-01-01').TotalSeconds - $old)|$cpu|$gpu|the CPU's own sensor`nIntel|CPU Package|$cpu`nEND $end`n"); [Array]::Copy($t, $b, $t.Length); return , $b }
Reset; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO $rows; $script:shared['Global\PCScannerTemps'] = Own '66.5' '51.0'; Check 'PC Scanner Temps goes first' "$(Now 8) $($m.Gpu) $(Get-TempLine)" '66.5 51 Q,PC Scanner Temps'
Reset; $script:shared['Global\PCScannerTemps'] = Own '66.5' '51.0' 60; Check 'but not if it stopped a minute ago' (Now 8) '-'
Reset; $script:shared['Global\PCScannerTemps'] = Own '66.5' '51.0' 0 6; Check 'or was caught while writing' (Now 8) '-'
Reset; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO $rows; $script:shared['Global\PCScannerTemps'] = Own '-1.0' '51.0'; Check 'without a CPU sensor the next one is used' (Now 8) '71.5'

# --- picking and changing
Reset; $script:open = 'HWiNFO64', 'Core Temp'; $script:shared['CoreTempMappingObjectEx'] = CoreTemp @(, 63) 0 0; Check 'skips one that is not sharing' "$(Now 8) $($script:tempFound -join '')" '63 021000000'
$script:shared.Clear(); $script:open = @(); $x = Now 8; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO $rows; $script:open = 'HWiNFO64'; $y = foreach ($i in 1..40) { Now 8 }; Check 'closed, and later another one opened' "$x $($y[-1]) $($script:tempFrom)" '- 71.5 HWiNFO'
$script:m = $null; foreach ($cut in 0, 3, 43, 500, 1000) { Reset; $script:open = 'HWiNFO64', 'Core Temp', 'MSIAfterburner', 'aida64', 'GPU-Z'; $junk = New-Object byte[] $cut; (New-Object Random $cut).NextBytes($junk); foreach ($k in 'Global\HWiNFO_SENS_SM2', 'CoreTempMappingObjectEx', 'MAHMSharedMemory', 'AIDA64_SensorValues', 'GPUZShMem') { $script:shared[$k] = $junk }; if ((Now 8) -ne '-') { Check "junk of $cut bytes" 'a number' 'nothing' } }
$half = (HWiNFO $rows)[0..700]; Reset; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = [byte[]]$half; Check 'cut-off and junk memory is ignored' (Now 8) '-'
Reset; Start-TempScan; Check 'the scan at the start' (Get-TempReport) 'CPU temperature from nothing | Windows: made up, never changes'
Check 'and what to do about it' ((Get-TempTip) -like '*Real temperatures*') 'True'

# The line for the start-up screen
Reset; $x = Now 8; $x = Get-TempLine; $script:open = 'HWiNFO64'; $script:shared['Global\HWiNFO_SENS_SM2'] = HWiNFO $rows; $script:monitorCheck = 0; $y = Now 8; $y = Get-TempLine
Reset; $z = Run (@(, @(8, @{ TZ = 60 })) + @(, @(5, @{ TZ = 53 }))); Check 'the line for the start-up screen' "$x $y $(Get-TempLine)" 'Q,- Q,HWiNFO memory Q,Windows ACPI'

# The app asks for the names when it was just opened
$a = $code.IndexOf('function Read-App('); . ([scriptblock]::Create($code.Substring($a, $code.IndexOf("`n}", $a) + 2 - $a)))
$x = foreach ($hello in 'PCSCAN3 87 6.8 new', 'PCSCAN3 87 6.8 map0 new page=0', 'PCSCAN3 87 6.8 map0', 'PCSCAN3 87 6.6 brk', '') { $script:nameWant = $false; Read-App $hello; "$([int]$script:nameWant)" }; Check 'the app asks for the names' "$x $($script:app.Version)" '1 1 0 0 0 6.6'

# What the graphics card did last
$a = $code.IndexOf('$gpuFile = Join-Path'); $part2 = $code.Substring($a, $code.IndexOf('# For the log: what each', $a) - $a).Replace('$PSScriptRoot', '([IO.Path]::GetTempPath())'); $file = Join-Path ([IO.Path]::GetTempPath()) 'gpu_last.txt'; Remove-Item -LiteralPath $file
. ([scriptblock]::Create($part2)); $x = @(Get-GpuLine); Set-GpuLast @{ GpuTemp = 71; Gpu = 88 }; Set-GpuLast @{ GpuTemp = 46; Gpu = 0.4 }; $x += "$(Test-Path -LiteralPath $file)"; Set-GpuLast @{ GpuTemp = -1; Gpu = 0 }; $x += Get-GpuLine; . ([scriptblock]::Create($part2)); $x += Get-GpuLine; [IO.File]::WriteAllText($file, 'junk'); . ([scriptblock]::Create($part2)); $x += Get-GpuLine; Remove-Item -LiteralPath $file
Check 'the last GPU numbers are kept, also after a restart' "$x" 'g,0,0 False g,46,88 g,46,88 g,0,0'

# The second worker, which reads while you drive, needs every one of these too
$a = $code.IndexOf('function Start-Worker'); $part = $code.Substring($a, $code.IndexOf("`n}", $a) - $a)
$need = 'Test-Zone', 'Read-Monitor', 'Read-Zones', 'Read-Temps', 'Read-OwnTemps', 'Read-Source', 'Read-Shared', 'Get-Letters', 'New-Temp', 'Find-Temps', 'Pick-Temp', 'Add-Sensors', 'zoneSeen', 'cs', 'tempNames', 'tempPrograms', 'cpuNames', 'gpuNames' | Where-Object { $part -notlike "*'$_'*" }
Check 'the worker has all of it' "$need" ''
if ($bad) { exit 1 }
