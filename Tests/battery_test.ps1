# The laptop battery page: the sums behind the time left, with a pretend battery
$text = [IO.File]::ReadAllText("$PSScriptRoot/../Files/PC_Scanner.ps1")
$from = $text.IndexOf('# ---------- the laptop''s battery ----------'); $to = $text.IndexOf('# ---------- game mode ----------')
Invoke-Expression $text.Substring($from, $to - $from)
$bad = 0
function Check($name, $ok, $got) { if (-not $ok) { $script:bad++ }; Write-Host "$(if ($ok) { 'ok  ' } else { 'FAIL' }): $name -> $got" }
$t = [datetime]'2026-01-01'
function Say([hashtable]$c, [double]$minutes = 0) {
    $v = @{ Percent = 50; Online = $false; Charging = $false; Seconds = -1; Rate = -10000; Now = 25000; Full = 50000; Design = 60000; Volts = 154; Cycles = 312 }
    foreach ($k in $c.Keys) { $v[$k] = $c[$k] }
    $script:t = $script:t.AddMinutes($minutes); Get-CellLine $v $script:t
}
Check 'no battery' ((Get-CellLine $null $t) -eq 'o,0') 'o,0'
$l = Say @{}; Check 'it waits a moment first' ($l -eq 'o,2,50,100,-1,250,500,600,154,312,0,0') $l
$l = Say @{} 1; Check 'time until it is empty' ($l -eq 'o,2,50,100,150,250,500,600,154,312,1,0') $l
$l = Say @{ Rate = -60000; Percent = 49; Now = 24500 } 0.08; Check 'a short jump barely matters' ([int]$l.Split(',')[4] -in 105..146 -and $l.Split(',')[3] -eq '600') $l
$c = @{ Online = $true; Charging = $true; Rate = 40000; Percent = 50 }
[void](Say $c 0.1); $l = Say $c 1; Check 'time until it is full' ($l -eq 'o,1,50,400,45,250,500,600,154,312,1,0') $l
$l = Say @{ Online = $true; Charging = $true; Rate = 10000; Percent = 90; Now = 45000 } 60; Check 'the last part is slower' ([int]$l.Split(',')[4] -in 44..46 -and $l.EndsWith(',61,40')) $l
$l = Say @{ Online = $true; Rate = 0; Percent = 80; Now = 40000 } 1; Check 'held at 80%' ($l -like 'o,4,80,-1,-1,*') $l
$l = Say @{ Online = $true; Rate = 0; Percent = 100; Now = 50000 } 1; Check 'full' ($l -like 'o,3,100,-1,-1,*') $l
$l = Say @{ Online = $true; Rate = -15000; Percent = 70 } 1; Check 'the charger is too weak' ($l -like 'o,5,70,150,*') $l
$old = @{ Rate = $null; Now = $null; Full = $null; Design = $null; Volts = -1; Cycles = -1 }
[void](Say ($old + @{ Percent = 60 }) 1); $l = Say ($old + @{ Percent = 60; Seconds = 7200 }) 1; Check 'only what Windows says' ($l -eq 'o,2,60,-1,120,-1,-1,-1,-1,-1,1,0') $l
$l = Say ($old + @{ Percent = 55 }) 9; Check 'going by the percent' ($l -eq 'o,2,55,-1,110,-1,-1,-1,-1,-1,10,-5') $l
$l = Say @{ Now = 55; Full = 100; Design = 100; Rate = -20 } 1; Check 'one that counts in percent' ($l -like 'o,2,50,0,*,-1,-1,-1,154,312,*') $l
function Get-CimInstance($c) { [pscustomobject]@{ ChassisTypes = $script:type } }
$cs = [pscustomobject]@{ PCSystemType = 1 }; $type = @(3); $a = Test-Laptop; $type = @(10); $b = Test-Laptop; $cs.PCSystemType = 2; $type = @(3); $d = Test-Laptop
Check 'a desktop is not a laptop' (-not $a -and $b -and $d) "$a $b $d"
exit $bad
