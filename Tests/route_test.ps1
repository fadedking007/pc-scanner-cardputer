# Sends navigation messages through the real functions of the PC program.
$ErrorActionPreference = 'Stop'
$code = [IO.File]::ReadAllText("$PSScriptRoot/../Files/PC_Scanner.ps1")
$tree = [Management.Automation.Language.Parser]::ParseInput($code, [ref]$null, [ref]$null)
$want = 'Read-Gauge', 'Read-Road', 'Read-Route', 'Get-NavLine', 'Get-MapLine', 'Get-BrakeLine', 'Read-Land',  'Get-Kind'
$tree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -in $want }, $true) | ForEach-Object { . ([scriptblock]::Create($_.Extent.Text)) }
function Add-Speed($s) { }; function Read-Extra($s) { $script:other = $s }
$script:other = ''; $script:force = ''; $script:hit = 0; $script:limit = -1; $script:driveCount = 0; $script:modSeen = [datetime]::MinValue
$script:driveClock = $script:navClock = [Diagnostics.Stopwatch]::StartNew()
$script:nav = $script:navSent = $script:roadsSent = $script:place = ''; $script:route = $script:roads = $null; $script:mapWant = 0; $script:roadTurn = $false
$script:routeQueue = New-Object Collections.Queue; $script:roadQueue = New-Object Collections.Queue; $script:roadsWhen = [datetime]::MinValue
$script:gauge = New-Object Net.Sockets.UdpClient (New-Object Net.IPEndPoint ([Net.IPAddress]::Loopback), 0)
$to = $script:gauge.Client.LocalEndPoint; $from = New-Object Net.Sockets.UdpClient
$script:land = $null; $script:landQueue = New-Object Collections.Queue; $script:landSent = ''; $script:landWant = $false; $script:landWhen = [datetime]::MinValue
$bad = 0
function Check($name, $ok, $info) { if (-not $ok) { $script:bad++ }; "$(if ($ok) { 'ok  ' } else { 'FAIL' }) $name $info" }
function Say($text) { $b = [Text.Encoding]::ASCII.GetBytes($text); [void]$from.Send($b, $b.Length, $to) }
$drive = 'PCSCANDRIVE|3|2000|3000|0|90|50|95|0|50|0|0|1|2|3|0|400|800|900'
Say $drive; Say 'PCSCANNAV|4|1|2|300|5|100|900|10|60|0'; Say 'PCSCANNAV|4|1|2|298|5|100|898|10|60|0'; Start-Sleep -Milliseconds 50
$line = Read-Gauge; Check 'speed still goes first' ($line -like 'D,*')
Check 'only the newest turn message is sent' ((Get-NavLine) -eq 'n,4,1,2,298,5,100,898,10,60,0'); Check 'and only once' ($null -eq (Get-NavLine))
Say 'PCSCANNAV|4|1|2|296|5|100|896|10|60|0'; Start-Sleep -Milliseconds 20; [void](Read-Gauge); Check 'the same turn waits a moment' ($null -eq (Get-NavLine))
Say 'PCSCANNAV|4|2|2|296|5|100|896|10|60|0'; Start-Sleep -Milliseconds 20; [void](Read-Gauge); Check 'a change goes right away' ("$(Get-NavLine)" -like 'n,4,2,*')
Say ('PCSCANROAD|1|1|1|0|0|' + 'a' * 9); Say ('PCSCANROUTE|4|1|2|0|0|' + 'a' * 144); Say 'PCSCANROUTE|4|2|2|0|0|abcd'; Say $drive; Start-Sleep -Milliseconds 20; [void](Read-Gauge)
$got = foreach ($n in 1..8) { Get-MapLine }; $lines = @($got | Where-Object { $_ -and $_[0] -cin 'r', 'Y' } | ForEach-Object { $_.Substring(0, 5) })
Check 'the route goes ahead of the roads' (($lines -join ' ') -ceq 'r,4,1 r,4,2 Y,1,1') ($lines -join ' '); Check 'the car keeps moving in between' (@($got | Where-Object { $_ -like 'O,*' }).Count -eq 1)
Say 'PCSCANNAV|4|1|2|29'; Say 'PCSCANROUTE|4|1|4|0|0|abcd'; Say 'PCSCANROUTE|4|1|1|0|0|ab!d'; $script:nav = ''; Start-Sleep -Milliseconds 20; [void](Read-Gauge)
Check 'broken messages are ignored' (-not $script:nav -and -not $script:routeQueue.Count)
$script:brakesSent = $script:brakes = ''; $script:brakeWant = $true; $script:brakeClock = [Diagnostics.Stopwatch]::StartNew()
Say 'PCSCANBRAKE|412|-301|-300|20|8'; Say $drive; Start-Sleep -Milliseconds 220; [void](Read-Gauge); Check 'brakes go along' ((Get-BrakeLine) -ceq 'b,412,-301,-300,20,8')
Say 'PCSCANBRAKE|415|-301|-300|20|8'; $script:brakeWant = $false; Start-Sleep -Milliseconds 220; [void](Read-Gauge); Check 'but less often when that screen is closed' ($null -eq (Get-BrakeLine))
$script:bump = 0; Say $drive.Replace('|1|2|3|0|', '|1|2|-450|0|'); Say $drive; Start-Sleep -Milliseconds 20; [void](Read-Gauge); Check 'a short bump is not lost' ($script:force -eq '1,2,-450') $script:force
$piece = '0' * 130
foreach ($api in 87, 900) {
    $script:app = @{ Api = $api; Version = '6.6' }; $script:land = $null; $script:landSent = ''; $script:landQueue.Clear(); $script:roadQueue.Clear(); $script:routeQueue.Clear()
    foreach ($n in 1..22) { Say "PCSCANLAND|7|$n|22|-10|4|123|25|2|$(if ($n -eq 22) { '0' * 65 } else { $piece })" }; Say 'PCSCANLAND|7|1|22|-10|4|123|25|2|short'; Say $drive; Start-Sleep -Milliseconds 40; [void](Read-Gauge)
    $got = @(foreach ($n in 1..60) { Get-MapLine }) | Where-Object { $_ -clike 'l,*' }
    Check "the land goes to api $api" (@($got).Count -eq $(if ($api -eq 900) { 22 } else { 0 })) "$(@($got).Count) pieces"
}
Check 'and looks right' ($got[0] -ceq "l,7,1,22,-10,4,123,25,2,$piece")
exit $bad
