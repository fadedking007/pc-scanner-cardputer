# Installs the Windows part of PC Scanner for Cardputer: the PC program and the mods for BeamNG and Project Zomboid.
# Install_Cardputer.ps1 puts it on the Cardputer itself, and then runs this one.
#
# With -Flipper it also puts the matching app on a Flipper Zero, for people who have both. PC Scanner also runs this by itself,
# with -Update, once you say yes to a new version. It needs no admin rights, downloads nothing, and only touches these places:
#   - %LOCALAPPDATA%\PC Scanner, and shortcuts on the desktop, in the Start menu and in Startup
#   - /ext/apps/USB/pc_scanner.fap on the Flipper, only with -Flipper
#   - pc_scanner_dash.zip in BeamNG's mods folder
#   - Zomboid\mods\PCScanner in your user folder, for Project Zomboid
param([switch]$Pc, [switch]$Flipper, [switch]$BeamNG, [switch]$Zomboid, [switch]$Remove, [switch]$Update)
$ErrorActionPreference = 'Stop'
$all = -not ($Pc -or $Flipper -or $BeamNG -or $Zomboid)
# Older versions ask for the mods with only -BeamNG when they update
if ($Update -and $BeamNG) { $Zomboid = $true }
$here = $PSScriptRoot
$latin = [Text.Encoding]::GetEncoding(28591)
$program = Join-Path $env:LOCALAPPDATA 'PC Scanner'
$appPath = '/ext/apps/USB/pc_scanner.fap'
# Which app fits which firmware. The number is the firmware's "API major" version.
$builds = @{ 87 = 'pc_scanner_momentum.fap'; 88 = 'pc_scanner_official_unleashed_roguemaster.fap' }
$results = New-Object 'System.Collections.Generic.List[object]'
$script:link = $null
$script:heard = ''

function Say([string]$text, [string]$color = 'Gray') { Write-Host "    $text" -ForegroundColor $color }
function Add-Result([string]$name, [string]$state, [string]$note) { $results.Add([pscustomobject]@{ Name = $name; State = $state; Note = $note }) }
function Update-Window { }
function Close-Link { if ($script:link) { try { $script:link.Close() } catch { } }; $script:link = $null; $script:heard = '' }

# ---------- the Windows program ----------

function Get-Shortcuts { foreach ($p in 'Desktop', 'Programs', 'Startup') { Join-Path ([Environment]::GetFolderPath($p)) 'PC Scanner.lnk' } }

function Stop-Scanner {
    Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" |
        Where-Object { $_.CommandLine -like '*PC_Scanner.ps1*' } |
        ForEach-Object {
            # Its graphics card helper has to go too, or that can hold on to the BeamNG port
            Get-CimInstance Win32_Process -Filter "Name='nvidia-smi.exe' AND ParentProcessId=$($_.ProcessId)" |
                ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
            Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue
        }
    Start-Sleep -Milliseconds 500
}

function Install-Program {
    Stop-Scanner
    [void](New-Item -ItemType Directory -Force $program)
    Copy-Item (Join-Path $here 'PC_Scanner.ps1') $program -Force
    # The PC program uses these to keep the Cardputer and the Flipper up to date
    foreach ($name in @($builds.Values) + 'pc_scanner_parts.txt' + 'pc_scanner_card_parts.txt' + 'pc_scanner_cardputer.bin') { Copy-Item (Join-Path $here $name) $program -Force }
    # The app for the real temperatures. It does nothing until you turn it on.
    if (Test-Path -LiteralPath (Join-Path $here 'Temps')) {
        $temps = Join-Path $program 'Temps'
        Get-Process 'PC Scanner Temps' -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$temps\*" } | Stop-Process -Force -ErrorAction SilentlyContinue
        [void](New-Item -ItemType Directory -Force $temps)
        Copy-Item (Join-Path $here 'Temps\*') $temps -Force -ErrorAction SilentlyContinue
    }
    # During an update the Flipper shows what was done here too
    if ($Update) { [IO.File]::WriteAllText((Join-Path $program 'installed.txt'), "PC program`r`n") }
    foreach ($path in Get-Shortcuts) {
        # conhost keeps this a plain hidden window, even where Windows Terminal is the default
        $s = (New-Object -ComObject WScript.Shell).CreateShortcut($path)
        $s.TargetPath = Join-Path $env:SystemRoot 'System32\conhost.exe'
        $s.Arguments = 'powershell.exe -NoProfile -MTA -ExecutionPolicy Bypass -WindowStyle Hidden -File "' + (Join-Path $program 'PC_Scanner.ps1') + '" -Background'
        $s.WorkingDirectory = $program
        $s.WindowStyle = 7   # minimized until it hides itself
        $s.IconLocation = (Join-Path $env:SystemRoot 'System32\shell32.dll') + ',15'
        $s.Description = 'Sends PC temps, games and BeamNG to a Cardputer'
        $s.Save()
    }
    Start-Process (@(Get-Shortcuts)[0])
    Say 'Installed and running. It starts by itself with Windows' 'Green'
    Add-Result 'PC program' 'OK' 'look for the orange gauge near the clock'
}

# ---------- the Flipper ----------

function Test-QFlipper { [bool](Get-Process qFlipper -ErrorAction SilentlyContinue) }

function Find-Port {
    $found = @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE '%VID_0483&PID_5740%'")
    # The app's own port (MI_02) belongs to the PC program, so leave that one alone
    foreach ($d in $found) { if ($d.DeviceID -notmatch 'MI_02' -and $d.Name -match '\((COM\d+)\)') { return $Matches[1] } }
    return $null
}

function Open-Port([string]$name) {
    $p = New-Object IO.Ports.SerialPort $name, 115200
    $p.WriteTimeout = 5000
    $p.ReadTimeout = 2000
    $p.DtrEnable = $true
    $p.Open()
    return $p
}

function Send-Bytes([byte[]]$bytes) {
    for ($i = 0; $i -lt $bytes.Length; $i += 1024) {
        $script:link.Write($bytes, $i, [math]::Min(1024, $bytes.Length - $i))
    }
}

function Send-Text([string]$text) { Send-Bytes $latin.GetBytes($text) }

function Read-More {
    $n = $script:link.BytesToRead
    if ($n -le 0) { [Threading.Thread]::Sleep(5); Update-Window; return }
    $buffer = New-Object byte[] $n
    $got = $script:link.Read($buffer, 0, $n)
    $script:heard += $latin.GetString($buffer, 0, $got)
}

function Read-Until([string]$mark, [int]$ms = 8000) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        $i = $script:heard.IndexOf($mark, [StringComparison]::Ordinal)
        if ($i -ge 0) {
            $text = $script:heard.Substring(0, $i)
            $script:heard = $script:heard.Substring($i + $mark.Length)
            return $text
        }
        if ($watch.ElapsedMilliseconds -gt $ms) { throw 'the Flipper stopped answering' }
        Read-More
    }
}

function Read-Exactly([int]$count) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($script:heard.Length -lt $count) {
        if ($watch.ElapsedMilliseconds -gt 8000) { throw 'the Flipper stopped sending' }
        Read-More
    }
    $text = $script:heard.Substring(0, $count)
    $script:heard = $script:heard.Substring($count)
    return $text
}

function Invoke-Flipper([string]$command, [int]$ms = 15000) {
    Send-Text "$command`r"
    [void](Read-Until "`r`n")          # the command, repeated back
    $out = (Read-Until '>: ' $ms) -replace '\x1b\[[0-9;?]*[A-Za-z]', ''
    if ($out -match 'Storage error: (.+)') { throw "the Flipper said: $($Matches[1].Trim())" }
    return $out.Trim()
}

function Send-Leave {
    $body = 'X,1'
    $sum = 0
    foreach ($b in $latin.GetBytes($body)) { $sum = $sum -bxor $b }
    Send-Text ("`n{0}*{1:X2}`n" -f $body, $sum)
}

function Assert-Path([string]$path, [string[]]$roots) {
    if ($path -cnotmatch '^/ext/[A-Za-z0-9 ._/()+-]+$' -or $path -match '\.\.' -or $path -match '//') { throw "not allowed: $path" }
    if ($roots) {
        foreach ($r in $roots) { if ($path.StartsWith($r, [StringComparison]::Ordinal) -and $path.Length -gt $r.Length) { return } }
        throw "not allowed there: $path"
    }
}

function Get-Hash([byte[]]$bytes) {
    $md5 = [Security.Cryptography.MD5]::Create()
    try { return ([BitConverter]::ToString($md5.ComputeHash($bytes)) -replace '-', '').ToLower() } finally { $md5.Dispose() }
}

function Test-Flipper([string]$path) {
    try { [void](Invoke-Flipper "storage stat `"$path`""); return $true } catch {
        if ("$_" -match 'not exist') { return $false }
        throw
    }
}

function Add-Folders([string]$path) {
    $parts = $path.Trim('/').Split('/')
    $folder = '/' + $parts[0]
    for ($i = 1; $i -lt $parts.Length - 1; $i++) {
        $folder += '/' + $parts[$i]
        if (-not (Test-Flipper $folder)) { [void](Invoke-Flipper "storage mkdir `"$folder`"") }
    }
}

function Send-File([string]$local, [string]$path) {
    $bytes = [IO.File]::ReadAllBytes($local)
    if (-not $bytes.Length) { throw 'the file is empty' }
    $want = Get-Hash $bytes
    $temp = "$path.new"
    Add-Folders $path
    if (Test-Flipper $temp) { [void](Invoke-Flipper "storage remove `"$temp`"") }
    for ($at = 0; $at -lt $bytes.Length; $at += 4096) {
        $size = [math]::Min(4096, $bytes.Length - $at)
        $part = New-Object byte[] $size
        [Array]::Copy($bytes, $at, $part, 0, $size)
        Send-Text "storage write_chunk `"$temp`" $size`r"
        [void](Read-Until "`r`n")
        $answer = Read-Until "`r`n"
        if ($answer -notmatch 'Ready') { [void](Read-Until '>: '); throw "the Flipper said: $answer" }
        Send-Bytes $part
        $after = Read-Until '>: ' 15000
        if ($after -match 'Storage error: (.+)') { throw "the Flipper said: $($Matches[1].Trim())" }
        Write-Progress -Activity 'Sending to the Flipper' -PercentComplete (100 * ($at + $size) / $bytes.Length)
    }
    Write-Progress -Activity 'Sending to the Flipper' -Completed
    $have = Invoke-Flipper "storage md5 `"$temp`"" 60000
    if ($have -ne $want) {
        [void](Invoke-Flipper "storage remove `"$temp`"")
        throw 'the copy did not match, so nothing was changed'
    }
    if (Test-Flipper $path) { [void](Invoke-Flipper "storage remove `"$path`"") }
    [void](Invoke-Flipper "storage rename `"$temp`" `"$path`"")
    $have = Invoke-Flipper "storage md5 `"$path`"" 60000
    if ($have -ne $want) { throw 'the final check failed' }
    Say "Installed and checked: $path ($($bytes.Length) bytes, md5 $want)" 'Green'
}

# Returns what's in the way, or nothing once it's connected
function Connect-Once {
    if (Test-QFlipper) { return 'Close qFlipper, then this carries on by itself' }
    $name = Find-Port
    if (-not $name) { return 'Plug your Flipper into this PC with a USB cable, and unlock it' }
    try {
        Close-Link
        $script:link = Open-Port $name
        Send-Text "`r"
        try {
            [void](Read-Until '>: ' 2500)
            Start-Sleep -Milliseconds 300
            while ($script:link.BytesToRead -gt 0) { Read-More }
            $script:heard = ''
            [void](Invoke-Flipper 'loader info' 4000)
            return ''
        } catch {
            Send-Leave
            Start-Sleep -Milliseconds 300
            Close-Link
            return 'Press Back on the Flipper until you see its home screen'
        }
    } catch {
        Close-Link
        return 'Another program is using the Flipper. Close it, then this carries on by itself'
    }
}

function Test-Skip {
    try { return [Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'S' } catch { return $false }
}

# Waits for the Flipper. Returns false if the person skips it or walks away.
function Connect-Flipper([int]$seconds) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $told = ''
    while ($watch.Elapsed.TotalSeconds -lt $seconds) {
        $problem = Connect-Once
        if (-not $problem) { return $true }
        if ($problem -ne $told -and ($watch.Elapsed.TotalSeconds -gt 4 -or $problem -like 'Plug*' -or $problem -like 'Close*')) {
            Say "$problem  (or press S to skip)" 'Yellow'
            $told = $problem
        }
        foreach ($n in 1..10) { if (Test-Skip) { return $false }; Start-Sleep -Milliseconds 120 }
    }
    return $false
}

function Install-App {
    if (-not (Connect-Flipper 180)) {
        Say 'Skipped' 'Yellow'
        Add-Result 'Flipper app' 'SKIPPED' 'plug it in and run INSTALL again'
        return
    }
    $info = Invoke-Flipper 'device_info' 8000
    $major = if ($info -match 'firmware_api_major\s*:\s*(\d+)') { [int]$Matches[1] } else { 0 }
    $origin = if ($info -match 'firmware_origin_fork\s*:\s*(\S+)') { $Matches[1] } else { 'your' }
    Say "Found your Flipper ($origin firmware)"
    if (-not $builds.ContainsKey($major)) {
        Say "This download doesn't have a version for that firmware (API $major)" 'Yellow'
        Add-Result 'Flipper app' 'SKIPPED' "no version for firmware API $major. Update the Flipper, or get a newer PC Scanner"
        return
    }
    $local = Join-Path $here $builds[$major]
    if ((Test-Flipper $appPath) -and (Invoke-Flipper "storage md5 `"$appPath`"" 60000) -eq (Get-Hash ([IO.File]::ReadAllBytes($local)))) {
        Say 'The app is already up to date' 'Green'
    } else {
        Say 'Copying the app...'
        Send-File $local $appPath
    }
    Add-Result 'Flipper app' 'OK' 'on the Flipper: Apps > USB > PC Scanner'
}

# ---------- BeamNG ----------

function Find-BeamNG {
    $places = @()
    $ini = Join-Path $env:LOCALAPPDATA 'BeamNG\BeamNG.drive.ini'
    if ((Test-Path -LiteralPath $ini) -and [IO.File]::ReadAllText($ini) -match '(?im)^\s*userfolder\s*=\s*"?([^"\r\n]+?)"?\s*$') {
        $custom = [Environment]::ExpandEnvironmentVariables($Matches[1])
        $places += (Join-Path $custom 'current'), $custom
    }
    $places += Join-Path $env:LOCALAPPDATA 'BeamNG\BeamNG.drive\current'
    # Before version 0.37 there was one folder for each version
    $old = Join-Path $env:LOCALAPPDATA 'BeamNG.drive'
    if (Test-Path -LiteralPath $old) {
        $places += Get-ChildItem -LiteralPath $old -Directory | Where-Object { $_.Name -match '^0\.(\d+)$' -and [int]$Matches[1] -ge 32 } |
            Sort-Object { [int]($_.Name -replace '^0\.', '') } -Descending | ForEach-Object { $_.FullName }
    }
    foreach ($p in $places) {
        foreach ($inside in 'settings', 'mods') { if (Test-Path -LiteralPath (Join-Path $p $inside)) { return $p } }
    }
    return $null
}

function Install-Mod {
    $folder = Find-BeamNG
    if (-not $folder) {
        Say "BeamNG.drive isn't on this PC, so there's nothing to do"
        Add-Result 'BeamNG mod' 'SKIPPED' "BeamNG isn't on this PC. Everything else still works"
        return
    }
    $mods = Join-Path $folder 'mods'
    # An update doesn't bring the mod back if you took it out
    if ($Update -and -not (Test-Path -LiteralPath (Join-Path $mods 'pc_scanner_dash.zip'))) { return }
    [void](New-Item -ItemType Directory -Force $mods)
    Copy-Item (Join-Path $here 'pc_scanner_dash.zip') $mods -Force
    Say 'Added the mod' 'Green'
    $open = [bool](Get-Process 'BeamNG.drive*' -ErrorAction SilentlyContinue)
    if ($Update) { [IO.File]::AppendAllText((Join-Path $program 'installed.txt'), "BeamNG mod`r`n") }
    Add-Result 'BeamNG mod' 'OK' $(if ($open) { 'close BeamNG and open it again' } else { 'just get in a car and drive' })
}

# ---------- Project Zomboid ----------

# The mod goes in the game's own folder for mods. You turn it on in the game, in the Mods menu.
function Install-Zomboid {
    $folder = Join-Path $env:USERPROFILE 'Zomboid'
    if (-not (Test-Path -LiteralPath $folder)) {
        if ($Update) { return }
        Say "Project Zomboid isn't on this PC, or it was never opened, so there's nothing to do"
        Add-Result 'Zomboid mod' 'SKIPPED' "Project Zomboid isn't on this PC. Everything else still works"
        return
    }
    $mine = Join-Path $folder 'mods\PCScanner'
    $marker = Join-Path $program 'zomboid_mod.txt'
    # An update doesn't bring the mod back if you took it out
    if ($Update -and (Test-Path -LiteralPath $marker) -and -not (Test-Path -LiteralPath $mine)) { return }
    if (Test-Path -LiteralPath $mine) { Remove-Item -LiteralPath $mine -Recurse -Force }
    [void](New-Item -ItemType Directory -Force (Join-Path $folder 'mods'))
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory((Join-Path $here 'pc_scanner_zomboid.zip'), (Join-Path $folder 'mods'))
    if (Test-Path -LiteralPath $program) { [IO.File]::WriteAllText($marker, 'The Project Zomboid mod was installed. An update leaves it out if you removed it since.') }
    Say 'Added the mod. Turn it on in the game: Mods > PC Scanner' 'Green'
    if ($Update) { [IO.File]::AppendAllText((Join-Path $program 'installed.txt'), "Zomboid mod`r`n") }
    Add-Result 'Zomboid mod' 'OK' 'turn on "PC Scanner" in the Mods menu of the game'
}

# ---------- removing ----------

function Remove-All {
    if ($all -or $Pc) {
        Stop-Scanner
        foreach ($f in Get-Shortcuts) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f } }
        # The part that reads the real temperatures is in Program Files, so Windows asks for permission
        $temps = Join-Path $program 'Temps'
        $exe = Join-Path $temps 'PC Scanner Temps.exe'
        if ((Test-Path -LiteralPath (Join-Path $env:ProgramFiles 'PC Scanner Temps')) -and (Test-Path -LiteralPath $exe)) {
            try { Start-Process -FilePath $exe -ArgumentList '-remove' -Verb RunAs -Wait; Add-Result 'Temperatures' 'REMOVED' 'the PawnIO driver is still there. You can remove it in Settings > Apps' }
            catch { Add-Result 'Temperatures' 'SKIPPED' 'Windows did not get permission, so that part is still there' }
        }
        if ((Test-Path -LiteralPath $temps) -and -not (Test-Path -LiteralPath (Join-Path $env:ProgramFiles 'PC Scanner Temps'))) { Remove-Item -LiteralPath $temps -Recurse -Force }
        $extra = Join-Path $program 'update'
        if (Test-Path -LiteralPath $extra) { Remove-Item -LiteralPath $extra -Recurse -Force }
        foreach ($n in @('PC_Scanner.ps1', 'PC_Scanner_log.txt', 'link.txt', 'updating.txt', 'no_update_checks.txt', 'installed.txt', 'temp_tip.txt', 'gpu_last.txt', 'zomboid_mod.txt', 'pc_scanner_parts.txt', 'pc_scanner_card_parts.txt', 'pc_scanner_cardputer.bin') + $builds.Values) {
            $f = Join-Path $program $n
            if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f }
        }
        $left = if (Test-Path -LiteralPath $program) { @(Get-ChildItem -LiteralPath $program -Force).Count } else { 0 }
        if (-not $left -and (Test-Path -LiteralPath $program)) { Remove-Item -LiteralPath $program }
        if (-not $all) { Say 'PC Scanner is still on the Cardputer. To replace it, put something else on it with M5Burner' }
        Add-Result 'PC program' 'REMOVED' $(if ($left) { "your BeamNG drives and checklist are still in $program" } else { '' })
    }
    if ($all -or $BeamNG) {
        $folder = Find-BeamNG
        $file = if ($folder) { Join-Path $folder 'mods\pc_scanner_dash.zip' }
        if ($file -and (Test-Path -LiteralPath $file)) { Remove-Item -LiteralPath $file; Add-Result 'BeamNG mod' 'REMOVED' '' }
    }
    if ($all -or $Zomboid) {
        foreach ($f in 'mods\PCScanner', 'mod_storage\pcscanner') {
            $f = Join-Path (Join-Path $env:USERPROFILE 'Zomboid') $f
            if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Recurse -Force; if ($f -like '*PCScanner' -and $f -like '*mods*') { Add-Result 'Zomboid mod' 'REMOVED' '' } }
        }
    }
    if ($all -or $Flipper) {
        if ((Find-Port) -and (Connect-Flipper 20)) {
            if (Test-Flipper $appPath) { [void](Invoke-Flipper "storage remove `"$appPath`"" 10000) }
            Add-Result 'Flipper app' 'REMOVED' ''
        } else { Add-Result 'Flipper app' 'SKIPPED' 'the Flipper is not plugged in. You can delete the app with qFlipper' }
    }
}

# ---------- start ----------

function Start-Step([string]$name, [scriptblock]$work) {
    $script:step++
    Write-Host ''
    Write-Host "  [$($script:step)/$($script:steps)] $name" -ForegroundColor Cyan
    try { & $work } catch {
        Say "That didn't work: $($_.Exception.Message)" 'Red'
        Add-Result $name 'FAILED' $_.Exception.Message
    } finally { Close-Link }
}

function Start-Installer {
    Write-Host ''
    Write-Host '  PC SCANNER for Cardputer' -ForegroundColor Yellow
    $script:step = 0
    if ($Remove) {
        $script:steps = 1
        Start-Step 'Removing' { Remove-All }
    } else {
        $script:steps = if ($all) { 4 } else { [int]$Pc.IsPresent + [int]$Flipper.IsPresent + [int]$BeamNG.IsPresent + [int][bool]$Zomboid }
        if ($all -or $Pc) { Start-Step 'PC program' { Install-Program } }
        if ($all -or $BeamNG) { Start-Step 'BeamNG mod' { Install-Mod } }
        if ($all -or $Zomboid) { Start-Step 'Project Zomboid mod' { Install-Zomboid } }
        if ($all -or $Flipper) { Start-Step 'Flipper app' { Install-App } }
    }
    Write-Host ''
    Write-Host '  ----------------------------------------------------------'
    foreach ($r in $results) {
        $color = switch ($r.State) { 'FAILED' { 'Red' } 'SKIPPED' { 'Yellow' } default { 'Green' } }
        Write-Host ('  {0,-9}' -f $r.State) -ForegroundColor $color -NoNewline
        Write-Host ('{0,-13}{1}' -f $r.Name, $r.Note)
    }
    Write-Host ''
    if (-not $Remove -and -not @($results | Where-Object { $_.State -ne 'OK' }).Count) { Write-Host $(if ($Flipper) { '  All done! Open PC Scanner on your Flipper.' } else { '  That part is done.' }) -ForegroundColor Green; Write-Host '' }
}

if ($MyInvocation.InvocationName -ne '.') { Start-Installer }
