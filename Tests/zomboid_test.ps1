# The PC program's part for Project Zomboid, without the game. Works on Linux too.
$code = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../Files/PC_Scanner.ps1')) -replace "`r", ''
$tmp = Join-Path ([IO.Path]::GetTempPath()) 'pcs_zomb'; if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }; [void](New-Item -ItemType Directory $tmp)
$a = $code.IndexOf('# ---------- Project Zomboid ----------'); $b = $code.IndexOf("`n}`n", $code.IndexOf('function Get-ZombGoodbye {')) + 3
$env:USERPROFILE = $tmp
. ([scriptblock]::Create($code.Substring($a, $b - $a).Replace('$PSScriptRoot', '$tmp')))
$zombFile = Join-Path $tmp 'live.txt'; $script:roadQueue = New-Object Collections.Queue; $script:game = @{ Name = 'Project Zomboid'; Id = 1; Played = 65.7 }
function Get-MapLine { }; function Write-Log($t) { $script:log += "$t; " }; function Pause-For([int]$ms) { Start-Sleep -Milliseconds ([math]::Min(20, $ms)) }; function Get-FrontPath { Join-Path $tmp 'game/ProjectZomboid64.exe' }
$bad = 0
function Check($name, $ok, $got) { "{0}: {1} -> {2}" -f $(if ($ok) { 'ok  ' } else { $script:bad++; 'FAIL' }), $name, $got }
# a little map: Main St goes east and west through 10900, 9800, and Oak St north and south
$maps = Join-Path $tmp 'game/media/maps/Muldraugh, KY'; [void](New-Item -ItemType Directory $maps)
[IO.File]::WriteAllText("$maps/streets.xml", '<streets version="1"><street name="Main St" width="8"><points><point x="9000.0" y="9800.0"/><point x="12000.0" y="9800.0"/></points></street><street name="Oak St" width="6.5"><points><point x="10950.0" y="9000"/><point x="10950" y="9900.5"/><point x="11000" y="9950"/></points></street></streets>')
[IO.File]::WriteAllText("$maps/worldmap-annotations.lua", 'symbolsAPI:addUntranslatedText("MapLabel_WestPoint", "text-town", 11654, 6864) x("MapLabel_Muldraugh", "text-town", 10754, 9926)')
$body = (@('60,9,30') + @('100,0,0') * 15 + '55,1056,300') -join '|'
function Text([int]$n, [string]$known = ('f' * 256), [string]$more = '') { "PCSCANPZ|1|$n|42.23.0|0|0|0`nSTAT|88|42|10|33|95|12|0|0|0|0|0|0|370|97|140`nLIFE|200|37|14|5|9|7`nMOOD|002000001000000000000000`nBODY|$body`nDO|2|240|77|52|220|Caf$([char]0xE9) *guide*`nPOS|10900|9800|1|90|1`nCAR|11000|9000`nKNOWN|10368|9280|$known`nNOTE|10910|9800|`nNOTE|10950|9810|loot here`nDAY|0|1|16|27|-1|-1`nDAY|1|6|-15|24|14|22`nNEXT|24|30|4`nSKY|0|243|12|55|354|1230|Summer`nSKILL|5|50|Fitness`nSKILL|0|25|Long Blunt`n${more}END|$n`n" }
Check 'half a file is ignored' (-not (Read-ZombText (Text 5).Substring(0, 300))) ''
Check 'a whole one is not' (Read-ZombText (Text 5)) ''; Check 'the same one again is no news' (-not (Read-ZombText (Text 5))) ''
$script:zombMap = Import-ZombMap $maps; Check 'the streets' ($script:zombMap.Pieces.Count -eq 3 -and $script:zombMap.Towns[0][0] -eq 'West Point') "$($script:zombMap.Pieces.Count) pieces"
$n = Get-ZombNews
Check 'stats' ($n.s[0] -eq 'z,s,88,42,10,33,95,12,0,0,0,0,0,0,370,97,140') $n.s[0]
Check 'playing' ($n.q[0] -eq 'z,q,2') $n.q[0]
Check 'the body' ($n.b[0] -ceq ('z,b,3c00091e' + '64000000' * 15 + '370420ff')) $n.b[0]
Check 'reading' ($n.a[0] -match '^z,a,2,240,77,52,220,Cafe? guide$') $n.a[0]
Check 'the place, with north up' ($n.p[0] -eq 'z,p,10900,-9800,90,1,1,11000,-9000') $n.p[0]
Check 'street and town' ($n.n[0] -eq 'z,n,Main St, Muldraugh') $n.n[0]
Check 'weather' ($n.w[0] -eq 'z,w,0,243,12,55,354,1230,Summer' -and $n.d1[0] -eq 'z,d,1,6,-15,24,14,22' -and $n.e[0] -eq 'z,e,24,30,4') "$($n.w[0]) $($n.d1[0])"
Check 'time' ($n.l[0] -eq 'z,l,200,37,845,66') $n.l[0]
Check 'skills' ($n.k1[0] -eq 'z,k,1,2,0,25,Long Blunt') $n.k1[0]
Check 'your own notes' ($n.y0[0] -eq 'z,y,0,2,10910,-9800,' -and $n.y1[0] -eq 'z,y,1,2,10950,-9810,loot here') $n.y1[0]
$long = ($n.Values | ForEach-Object { $_[0].Length } | Measure-Object -Maximum).Maximum; Check 'everything fits in a message' ($long -lt 185) $long
$r = $script:roads; $l = $r.Lines[1]; Check 'found streets are on the map' ($r.Count -eq 1 -and $l -match '^Y,\d+,1,1,10900,-9800,([0-o]{27})$') $l
[void](Read-ZombText (Text 6 ('0' * 256))); $n = Get-ZombNews; Check 'and nothing else' ($script:roads.Lines[1] -match ',-9800,$' -and $n.n[0] -eq 'z,n,Muldraugh') "$($script:roads.Lines[1]) $($n.n[0])"
$west = -join (1..32 | ForEach-Object { 'ffff0000' }); [void](Read-ZombText (Text 7 $west)); [void](Get-ZombNews)
Check 'half found is half a street' (@($script:zombMap.Local).Count -eq 1 -and $script:zombMap.Local[0].At[2] -le 10896) "to $($script:zombMap.Local[0].At[2])"
# only what changed, a few at a time
$script:zomb.Sent = @{}; [void](Read-ZombText (Text 8)); $script:zombItems = @()
$first = @(Get-ZombLines 6); $then = @(Get-ZombLines 6); $all = @($first + $then + (Get-ZombLines 50)); $rest = @(Get-ZombLines 50)
Check 'a few at a time, the state first' ($first.Count -eq 6 -and $first[0] -eq 'z,q,2' -and $rest.Count -eq 0 -and @($all | Select-Object -Unique).Count -eq $all.Count) "$($first.Count), $($then.Count), $($all.Count) in all"
[void](Read-ZombText (Text 9).Replace('|88|42|', '|87|42|')); $l = @(Get-ZombLines 50); Check 'only what changed' ($l.Count -eq 1 -and $l[0] -like 'z,s,87,*') ($l -join ' ')
# the checklist
Read-ZombList; Check 'a list to start with' ($script:zombItems.Count -eq 5 -and $script:zombItems[0].Name -eq 'Find a safe house') $script:zombItems.Count
[IO.File]::WriteAllText($zombList, "[x] Water`r`nBoard up the windows, all of them`r`n`r`n[ ] Seeds`r`n"); $id = $script:zombListId; Read-ZombList
Check 'your own list' ($script:zombItems.Count -eq 3 -and $script:zombItems[0].Done -and $script:zombItems[1].Name -eq 'Board up the windows, al' -or $script:zombItems[1].Name.Length -le 23 -and $script:zombListId -ne $id) "$($script:zombItems | ForEach-Object { $_.Name })"
Save-ZombTicks 97 7; $same = [IO.File]::ReadAllText($zombList); Save-ZombTicks $script:zombListId 6; $now = [IO.File]::ReadAllText($zombList)
Check 'ticks are saved' ($same -like '`[x`] Water*' -and $now -eq "[ ] Water`r`n[x] Board up the windows, all of them`r`n`r`n[x] Seeds`r`n") ($now -replace '\r\n', ' / ')
# opening, closing, and a game without the mod
$script:zombMap = $null; $script:zomb.Number = ''; $script:zomb.Seen = [datetime]::MinValue; [IO.File]::WriteAllText($zombFile, (Text 20)); $script:got = @(); $script:log = ''
Send-Zomboid 300 { param($l) $script:got += $l }; Check 'the game with the mod' ($script:got -contains 'z,q,2' -and $script:got.Count -ge 13 -and $script:log -like '*3 pieces*sending*') "$($script:got.Count) lines, $script:log"
$script:zomb.Seen = (Get-Date).AddSeconds(-9); Check 'no news for a while' ((Get-ZombNews).q[0] -eq 'z,q,1') ''
$l = Get-ZombGoodbye; Check 'the game was closed' ($l -eq 'z,q,0' -and -not $script:roads) $l; $script:zomb.Until = [datetime]::MinValue; Check 'and that is it' ($null -eq (Get-ZombGoodbye)) ''
Remove-Item $zombFile; $script:got = @(); Send-Zomboid 100 { param($l) $script:got += $l }; Check 'without the mod it says it waits' ($script:got[0] -eq 'z,q,1' -and $script:got.Count -eq 1) ($script:got -join ' ')
# what happened, for the recap
function Look([hashtable]$c = @{}) {
    $script:look = [int]$script:look + 1; $v = @{ H = 90; Hours = 200; K = 37; Min = 5; Mood = '0'; B = '100,0,0'; Do = '0|-1|-1|0|0|Walking'; X = 10900; L = 5; Dead = 0 }; foreach ($k in $c.Keys) { $v[$k] = $c[$k] }
    [void](Read-ZombText "PCSCANPZ|1|$(5000 + $script:look)|42|0|0|$($v.Dead)`nSTAT|$($v.H)|0|0|0|95|0|0|0|0|0|0|0|370|97|140`nLIFE|$($v.Hours)|$($v.K)|14|$($v.Min)|9|7`nMOOD|000$($v.Mood)00000000000000000000`nBODY|$((@($v.B) + @('100,0,0') * 16) -join '|')`nDO|$($v.Do)`nPOS|$($v.X)|9800|0|0|1`nSKILL|$($v.L)|50|Fitness`nSKILL|0|25|Long Blunt`nEND|$(5000 + $script:look)`n"); Add-ZombTrip
}
New-ZombTrip; Look; Look @{ K = 40; X = 10910 }; Look @{ K = 40; X = 10910; H = 70; Mood = '3'; B = '80,3,20' }; Look @{ K = 40; X = 10910; H = 72; Mood = '4'; B = '80,258,20' }; Look @{ K = 40; X = 10910; H = 65; B = '80,770,20' }; Look @{ K = 40; X = 10910; H = 66; B = '80,258,20' }
$r = @{ K = 40; X = 10910; B = '80,258,20'; L = 6 }; Look ($r + @{ Do = '2|100|9|10|220|Book' }); Look ($r + @{ Do = '2|200|9|22|220|Book' }); Look ($r + @{ Do = '3|100|9|0|0|Apple' }); Look ($r + @{ Do = '3|500|9|0|0|Apple' }); Look ($r + @{ Do = '4|900|9|0|0|Plank' }); Look ($r + @{ Do = '4|100|9|0|0|Plank' })
Look ($r + @{ Do = '7|-1|-1|0|0|'; Min = 10 }); Look ($r + @{ Do = '7|-1|-1|0|0|'; Min = 50 }); $r.X = 10950; Look ($r + @{ Do = '0|-1|-1|0|0|Driving' }); $r.X = 20000; Look $r; Look @{ Dead = 1 }; Look @{ Dead = 1 }; Look @{ Hours = 0; K = 0; L = 0 }; Look @{ Hours = 0; K = 2; L = 1 }; Look @{ Hours = 900; K = 500; L = 9 }
$l = @(Get-ZombTripLines $script:zombTrip 77); Check 'the recap' ($l[0] -eq 'z,g,77,5,1,900,27,65,1,2,1,1,10,40,12,1,2,40,2' -and $l[1] -match '^z,u,77,0,0,1,Fitness$' -and $l.Count -eq 2) ($l -join ' '); $l = @(Get-ZombTripLines $script:zombTrip 78); Check 'a record only once' ($l[0] -like 'z,g,78,5,0,*' -and @(Get-Content $zombLog).Count -eq 2) (Get-Content $zombLog)[0]
Remove-Item $tmp -Recurse -Force
# The mod goes in the right place, comes along with an update, and stays out if you removed it
$tmp = Join-Path ([IO.Path]::GetTempPath()) 'pcs_zomb_in'; if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }; [void](New-Item -ItemType Directory "$tmp/Zomboid", "$tmp/local/PC Scanner")
$env:USERPROFILE = $tmp; $env:LOCALAPPDATA = "$tmp/local"
function Try-Install([switch]$Up) { . (Join-Path $PSScriptRoot '../Files/Installer.ps1') -BeamNG -Update:$Up; $program = Join-Path $env:LOCALAPPDATA 'PC Scanner'; function Say { }; Install-Zomboid; $results[0].State }
$lua = @(Get-ChildItem $tmp -Recurse -Filter 'PCScanner.lua').Count; $s = Try-Install; $files = @(Get-ChildItem $tmp -Recurse -File | ForEach-Object { $_.FullName.Substring($tmp.Length).Replace('\', '/') })
Check 'the installer puts the mod in' ($s -eq 'OK' -and ($files -like '*mods*PCScanner/42/media/lua/client/PCScanner.lua') -and ($files -like '*mods*PCScanner/42/mod.info')) "$s, $($files.Count) files"
Get-ChildItem $tmp -Recurse -Directory | Where-Object { $_.Name -like '*PCScanner' } | Remove-Item -Recurse -Force; $s = Try-Install -Up
Check 'an update leaves it out if you removed it' (-not @(Get-ChildItem $tmp -Recurse -Filter 'PCScanner.lua').Count) "$s"
Get-ChildItem $tmp -Recurse -Filter 'zomboid_mod.txt' | Remove-Item -Force; $s = Try-Install -Up; Check 'and the first update brings it' (@(Get-ChildItem $tmp -Recurse -Filter 'PCScanner.lua').Count -eq 1) "$s"
Remove-Item $tmp -Recurse -Force
exit [int]($bad -gt 0)
