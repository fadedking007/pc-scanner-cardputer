# Sends pretend messages from the BeamNG mod and checks what goes on to the Flipper. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
$a = $code.IndexOf('# The g-forces go along ten times a second'); $b = $code.IndexOf('# While driving, the slow readings', $a)
function Read-Extra { }; function Add-Speed { }
$script:driveClock = [Diagnostics.Stopwatch]::StartNew(); $script:modSeen = $script:driveSeen = [datetime]::MinValue; $script:driveCount = 0
. ([scriptblock]::Create($code.Substring($a, $b - $a)))
$script:gauge = New-Object Net.Sockets.UdpClient (New-Object Net.IPEndPoint ([Net.IPAddress]::Loopback), 44442)
$from = New-Object Net.Sockets.UdpClient
function Tell($t) { $x = [Text.Encoding]::ASCII.GetBytes($t); [void]$from.Send($x, $x.Length, '127.0.0.1', 44442) }
$bad = 0
function Check($name, $ok, $got) { "{0}: {1} -> {2}" -f $(if ($ok) { 'ok  ' } else { $script:bad++; 'FAIL' }), $name, $got }
$drive = 'PCSCANDRIVE|3|2682|6512|62|91|50|99|32|100|25|0'
Tell $drive; Start-Sleep -Milliseconds 120; $d = Read-Gauge; $g = Get-ForceLine
Check 'a mod without g-forces still works' ($d -match '^D,\d+,0,3,2682,6512,62,91,50,99,32,100,25,0$' -and -not $g) "$d $g"
Tell "$drive|120|-50|3|0"; Start-Sleep -Milliseconds 120; $d = Read-Gauge; $g = Get-ForceLine
Check 'g-forces go along' ($d -match ',25,0$' -and $g -eq 'P,120,-50,3,0') $g
Tell "$drive|1|2|3|0"; Start-Sleep -Milliseconds 30; $d = Read-Gauge; $g = Get-ForceLine
Check 'not more than ten times a second' ($d -and -not $g) "'$g'"
Tell "$drive|1|2|3|900"; Tell "$drive|4|5|6|1850"; Tell "$drive|7|8|9|0"; Start-Sleep -Milliseconds 30; $d = Read-Gauge; $g = Get-ForceLine
Check 'a crash goes right away and is never lost' ($g -eq 'P,7,8,9,1850') $g
Tell "$drive|1|1|1|0"; Start-Sleep -Milliseconds 120; [void](Read-Gauge); $g = Get-ForceLine
Check 'and only once' ($g -eq 'P,1,1,1,0') $g

# The mini map, from the same messages to what the Flipper gets
$app = $code.IndexOf('function Read-App('); . ([scriptblock]::Create($code.Substring($app, $code.IndexOf("`n}", $app) + 2 - $app)))
function Drain([int]$n) { $all = @(); foreach ($i in 1..$n) { $all += Get-MapLine }; return ,@($all | Where-Object { $_ }) }
$pieces = foreach ($i in 1..3) { "PCSCANROAD|7|$i|3|-120|45|" + ('0A`o?@[\5' * $(if ($i -eq 3) { 4 } else { 16 })) }
Tell "$drive|1|1|1|0|-480|1999|3599"; foreach ($x in $pieces) { Tell $x }; Start-Sleep -Milliseconds 50; [void](Read-Gauge)
Read-App "PCSCAN3 87 4.5`r`n"; $l = Drain 5
Check 'nothing is sent while the map is closed' ($l.Count -eq 0) $l.Count
Read-App "PCSCAN3 87 4.5 map0`r`n"; $l = Drain 8
Check 'all roads and the place go out' ($l.Count -eq 4 -and @($l -match '^Y,7,[123],3,-120,45,').Count -eq 3 -and $l -contains 'O,-480,1999,3599') "$($l.Count) lines"
Check 'they fit in a message' (($l | ForEach-Object { $_.Length } | Measure-Object -Maximum).Maximum -lt 185) (($l | ForEach-Object { $_.Length }) -join ' ')
foreach ($x in $pieces) { Tell $x }; Start-Sleep -Milliseconds 50; [void](Read-Gauge); Read-App "x PCSCAN3 87 4.5 map1 page=5`r`n"; $l = Drain 8
Check 'the same roads are not sent twice' (@($l -match '^Y').Count -eq 0) $l.Count
$script:roadsWhen = (Get-Date).AddSeconds(-9); Read-App "PCSCAN3 87 4.5 map0`r`n"; $l = Drain 8
Check 'unless the Flipper lost them' (@($l -match '^Y').Count -eq 3) $l.Count
Tell ($pieces[0] -replace '\|7\|', '|8|'); Start-Sleep -Milliseconds 50; [void](Read-Gauge); $l = Drain 4
Check 'half a map is never sent' (@($l -match '^Y').Count -eq 0) $l.Count
Read-Road 'PCSCANROAD|9|1|1|0|0|bad*stuff'; Check 'odd letters are refused' ($script:roads.Id -notmatch '^9') $script:roads.Id
Tell 'PCSCANLIMIT|2460'; Start-Sleep -Milliseconds 50; [void](Read-Gauge); $l = "$(Get-LimitLine) $(Get-LimitLine)"; Tell 'PCSCANLIMIT|0'; Start-Sleep -Milliseconds 50; [void](Read-Gauge); $l += Get-LimitLine
Check 'the speed limit goes along when it changes' ($l -eq 'J,2460 J,0') $l
$at = $code.IndexOf('# For the screen saver on the Flipper'); . ([scriptblock]::Create($code.Substring($at, $code.IndexOf('# ---------- main loop', $at) - $at)))
$script:fake = 0; function Get-Idle { $script:fake }
$l = foreach ($i in 0..14) { $script:fake = if ($i -lt 12) { 600 + $i } else { $i - 12 }; Get-IdleLine $i }; $l = @($l | Where-Object { $_ })
Check 'the PC says how long it was idle, and at once when it is not' (($l -join ' ') -eq 'V,600 V,605 V,610 V,0') ($l -join ' ')
if ($bad) { exit 1 }
