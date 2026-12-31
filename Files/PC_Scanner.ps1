# PC Scanner for Cardputer (Windows 10 and 11). It works with the Flipper Zero version too.
#
# Reads this PC's usage and temperatures once a second and sends them over the USB cable
# or Bluetooth to PC Scanner on an M5Stack Cardputer Adv or a Flipper Zero. It needs no admin rights and sends none of
# those readings over the internet.
#
# When it's plugged in it asks GitHub if there is a new version. It never installs one without being told to,
# and it checks the download first. Right-click the orange gauge to turn this off.
#
# The Cardputer can ask for exactly seven things, listed under "fixes" below: restart the PC, open
# one of three Settings pages or Task Manager, stop this program, or install a new version. Anything
# else is ignored.
#
# Game mode: it looks at which program is in front, and if that's a game it sends the game's name
# and how long you've played. For Roblox it also looks in Roblox's own log for lines about joining and
# leaving a game, because the Roblox app can be open without a game. It only asks Windows for the program's file name, and never
# touches the game itself.
#
# Screen saver: it asks Windows how many seconds ago the mouse or keyboard was used, never what was typed.
#
# BeamNG: while BeamNG.drive is open, this listens for the PC Scanner Dash mod on this PC only
# (127.0.0.1, port 4444) and passes what it says on to the Cardputer. Without the mod, the game's own
# OutGauge works too, but it has no check engine light, car names, resets and so on. Each drive is also written to BeamNG_drives.txt in
# this folder.
#
# Project Zomboid: while the game is open, this reads the small file that the PC Scanner mod for it writes
# (Zomboid\mod_storage\pcscanner\live.txt) and the street map in the game's folder. It changes neither of them.
# Your checklist is in "Zomboid checklist.txt" in this folder.
#
# When Flippy Claude has a new version of the Flipper app and there's no cable, this sends it to
# the app over Bluetooth.
#
# It writes PC_Scanner_log.txt in this folder with its first few readings, to help fix problems.
#
# Close this window to stop. When started with -Background there is no window: look for the
# gauge icon near the clock, and right-click it to stop.

param([switch]$Background)

$ErrorActionPreference = 'SilentlyContinue'
$None = -1
$version = '8.6'
$appVersion = '8.6'   # the app that comes with it. It only changes when the app does
$source = 'https://raw.githubusercontent.com/fadedking007/pc-scanner-cardputer/main/'

# Only one copy at a time
$mutex = New-Object Threading.Mutex($false, 'Local\PCScannerForFlipper')
$first = $true
try { $first = $mutex.WaitOne(0) } catch { }
if (-not $first) {
    Write-Host 'PC Scanner is already running. Look for its window on the taskbar.'
    if (-not $Background) { Start-Sleep -Seconds 4 }
    exit
}
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'

function Int($value) {
    if ($null -eq $value) { return $None }
    try { return [int][math]::Round([double]$value) } catch { return $None }
}

function Pack([string]$body) {
    $sum = 0
    foreach ($b in [Text.Encoding]::ASCII.GetBytes($body)) { $sum = $sum -bxor $b }
    return ('{0}*{1:X2}' -f $body, $sum) + "`n"
}

function Clean([string]$text, [int]$max) {
    $t = $text -replace '\(R\)|\(TM\)|\(C\)|CPU|Processor|\d+-Core|\d+th Gen|\d+rd Gen|Graphics|GeForce|with Radeon.*', ''
    $t = ($t -replace '@.*$', '' -replace '[^\x20-\x7E]', '' -replace '\*', '' -replace '\s+', ' ').Trim()
    if ($t.Length -gt $max) { $t = $t.Substring(0, $max).Trim() }
    return $t
}

# While the PC Scanner app is open, the Flipper shows up as two serial ports. The first
# (MI_00) belongs to qFlipper and Flippy Claude and is never touched here. The second (MI_02) is ours.
function Find-Flipper {
    $devices = @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE '%VID_0483&PID_5740%'")
    $script:usbSeen = ($devices | ForEach-Object { "$($_.Name) [$($_.DeviceID)] $($_.Status)" }) -join '; '
    foreach ($d in $devices) {
        if ($d.DeviceID -match 'MI_02' -and $d.Name -match '\((COM\d+)\)') {
            $script:usbId = $d.DeviceID
            return $Matches[1]
        }
    }
    # Without one, an M5Stack Cardputer that runs PC Scanner will do. Its port looks like any other ESP32's,
    # but it's only asked "is PC Scanner there?" a few times, the same as a Flipper.
    foreach ($d in @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE '%VID_303A&PID_1001%'")) {
        $script:usbSeen += "; $($d.Name) [$($d.DeviceID)] $($d.Status)"
        if ($d.DeviceID -match 'MI_00' -and $d.Name -match '\((COM\d+)\)') {
            $script:usbId = $d.DeviceID
            return $Matches[1]
        }
    }
    if ($devices.Count) { $script:note = 'open PC Scanner on the Flipper' }
    return $null
}

# ---------- USB ----------

# Other Flipper apps can also show two ports. So this asks "is PC Scanner there?" only a few
# times after each new connection, then leaves the port alone.
$script:quiet = ''    # the connection already known not to be the app
$script:tries = 0

function Get-Arrival {
    $when = (Get-PnpDeviceProperty -InstanceId $script:usbId -KeyName 'DEVPKEY_Device_LastArrivalDate').Data
    if ($when) { return "$($script:usbId) $($when.Ticks)" }
    return $script:usbId
}

# The app was closed on the Flipper: treat whatever shows up next as "not the app"
function Set-Quiet {
    Pause-For 3500
    if (Find-Flipper) { $script:quiet = Get-Arrival }
}

function Connect-Usb {
    if (-not [IO.Ports.SerialPort]::GetPortNames().Count) { $script:quiet = ''; return $null }
    $name = Find-Flipper
    if (-not $name) { $script:quiet = ''; return $null }
    $now = Get-Arrival
    if ($now -eq $script:quiet) { $script:note = 'open PC Scanner on the Flipper'; return $null }
    if ($now -ne $script:asking) { $script:asking = $now; $script:tries = 0 }
    $script:tries++
    if ($script:tries -ge 3) { $script:quiet = $now }
    $port = New-Object IO.Ports.SerialPort $name, 115200
    $port.WriteTimeout = 1000
    $port.DtrEnable = $true
    try {
        $port.Open()
        $port.Write((Pack 'Q,1'))
        foreach ($i in 1..15) {
            Start-Sleep -Milliseconds 100
            if ($port.BytesToRead -and $port.ReadExisting() -match 'PCSCAN') { $script:tries = 0; $script:quiet = ''; return $port }
        }
        $script:note = 'open PC Scanner on the Flipper'
    } catch { $script:note = 'USB is busy' }
    try { $port.Dispose() } catch { }
    return $null
}

function Get-Ports { return ([IO.Ports.SerialPort]::GetPortNames() | Sort-Object) -join ' ' }

# The cable is faster, so it's used whenever it's there. While on Bluetooth this looks for it every
# two seconds, and hands back the port once PC Scanner has answered on it. Until then Bluetooth stays
# connected, so nothing is lost if the cable only charges or another program has the port.
$script:portsWere = ''
$script:cableTries = 0
$script:cableLook = [DateTime]::MinValue

function Find-Cable([bool]$driving) {
    $now = Get-Date
    if (($now - $script:cableLook).TotalSeconds -lt 2) { return $null }
    $script:cableLook = $now
    $ports = Get-Ports
    if ($ports -ne $script:portsWere) { $script:portsWere = $ports; $script:cableTries = 0; $script:cableAgain = $now.AddSeconds(30) }
    if (-not $ports) { return $null }
    # Asking takes a moment. So after a few tries it waits, and doesn't ask again in the middle of a drive.
    if ($script:cableTries -ge 4) {
        if ($driving -or $now -lt $script:cableAgain) { return $null }
        $script:cableTries = 3
        $script:cableAgain = $now.AddSeconds(30)
    }
    $script:cableTries++
    return Connect-Usb
}

# ---------- Bluetooth ----------

$bleReady = $false
try {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime -ErrorAction Stop
    [void][Windows.Devices.Enumeration.DeviceInformation, Windows.Devices.Enumeration, ContentType = WindowsRuntime]
    [void][Windows.Devices.Bluetooth.BluetoothLEDevice, Windows.Devices.Bluetooth, ContentType = WindowsRuntime]
    [void][Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristic, Windows.Devices.Bluetooth, ContentType = WindowsRuntime]
    [void][Windows.Security.Cryptography.CryptographicBuffer, Windows.Security.Cryptography, ContentType = WindowsRuntime]
    $asTask = [WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
    } | Select-Object -First 1
    # PowerShell can't match these calls to a Bluetooth buffer by itself, so they are looked up here
    $writeValue = [Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristic].GetMethods() | Where-Object {
        $_.Name -eq 'WriteValueAsync' -and $_.GetParameters().Count -eq 1
    } | Select-Object -First 1
    $copyBytes = [Windows.Security.Cryptography.CryptographicBuffer].GetMethods() | Where-Object {
        $_.Name -eq 'CopyToByteArray'
    } | Select-Object -First 1
    $bleReady = $asTask -and $writeValue -and $copyBytes
} catch { }

$serviceId = [guid]'8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000'
$inputId = [guid]'19ed82ae-ed21-4c9d-4145-228e62fe0000'
$outputId = [guid]'19ed82ae-ed21-4c9d-4145-228e61fe0000'

function Wait-For($operation, [type]$type, [int]$seconds) {
    $task = $asTask.MakeGenericMethod($type).Invoke($null, @($operation))
    if ($task.Wait($seconds * 1000)) { return $task.Result }
    throw 'Bluetooth took too long'
}

# Windows hands back lists that PowerShell can't always index: asking for [0] can return the
# whole list again. This takes the first real item out, whichever way works.
function Get-First($list, [type]$type) {
    if ($null -eq $list) { throw "no $($type.Name)" }
    $whole = $list.PSObject.BaseObject
    if ($type.IsInstanceOfType($whole)) { return $whole }
    foreach ($item in $list) {
        if ($null -ne $item -and $type.IsInstanceOfType($item.PSObject.BaseObject)) { return $item.PSObject.BaseObject }
    }
    $at = [Collections.Generic.IReadOnlyList`1].MakeGenericType($type).GetProperty('Item')
    $item = $at.GetValue($whole, [object[]]@(0))
    if ($type.IsInstanceOfType($item)) { return $item }
    throw "no $($type.Name) in $($whole.GetType().Name)"
}

$script:bleTurn = 0

function Connect-Ble {
    if (-not $bleReady) { return $null }
    $device = $null
    $service = $null
    $step = 'looking'
    try {
        $filter = [Windows.Devices.Bluetooth.BluetoothLEDevice]::GetDeviceSelectorFromPairingState($true)
        $known = Wait-For ([Windows.Devices.Enumeration.DeviceInformation]::FindAllAsync($filter)) ([Windows.Devices.Enumeration.DeviceInformationCollection]) 5
        # A Flipper and a Cardputer can both be paired, so they take turns until one is there
        $hits = @($known | Where-Object { $_.Name -like 'PC Scan*' } | Sort-Object Name)
        if (-not $hits.Count) { return $null }
        $hit = $hits[$script:bleTurn++ % $hits.Count]
        $step = 'opening'
        $device = Wait-For ([Windows.Devices.Bluetooth.BluetoothLEDevice]::FromIdAsync($hit.Id)) ([Windows.Devices.Bluetooth.BluetoothLEDevice]) 5
        $fresh = [Windows.Devices.Bluetooth.BluetoothCacheMode]::Uncached
        $services = Wait-For ($device.GetGattServicesForUuidAsync($serviceId, $fresh)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattDeviceServicesResult]) 10
        if ("$($services.Status)" -ne 'Success' -or -not $services.Services.Count) { throw 'not in range' }
        $step = 'service'
        $service = Get-First $services.Services ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattDeviceService])
        # Flippy Claude shows this app's screen the same way, so ask Windows to share it
        try { [void](Wait-For ($service.OpenAsync([Windows.Devices.Bluetooth.GenericAttributeProfile.GattSharingMode]::SharedReadAndWrite)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattOpenStatus]) 5) } catch { }
        $chars = Wait-For ($service.GetCharacteristicsForUuidAsync($inputId, $fresh)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristicsResult]) 10
        if ("$($chars.Status)" -ne 'Success' -or -not $chars.Characteristics.Count) { throw 'no reply' }
        $link = @{ Device = $device; Service = $service; Input = Get-First $chars.Characteristics ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristic]) }
        $out = Wait-For ($service.GetCharacteristicsForUuidAsync($outputId, $fresh)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristicsResult]) 10
        if ("$($out.Status)" -eq 'Success' -and $out.Characteristics.Count) {
            $link.Output = Get-First $out.Characteristics ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristic])
        }
        $step = 'sending'
        Send-Ble $link 'Q,1'
        $script:bleTurn--   # the same one first, the next time
        return $link
    } catch {
        $script:bleProblem = "$step - $_"
        if ($service) { try { $service.Dispose() } catch { } }   # or the next try finds it busy
        if ($device) { try { $device.Dispose() } catch { } }
        return $null
    }
}

function Send-Ble($link, [string]$body) {
    $bytes = [Text.Encoding]::ASCII.GetBytes((Pack $body))
    $buffer = [Windows.Security.Cryptography.CryptographicBuffer]::CreateFromByteArray($bytes)
    $work = $writeValue.Invoke($link.Input, [object[]]@($buffer.PSObject.BaseObject))
    $status = Wait-For $work ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattCommunicationStatus]) 5
    if ("$status" -ne 'Success') { throw "Bluetooth said $status" }
}

# What the Flipper currently wants, if anything
function Read-Ble($link) {
    if (-not $link.Output) { return '' }
    $got = Wait-For ($link.Output.ReadValueAsync([Windows.Devices.Bluetooth.BluetoothCacheMode]::Uncached)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattReadResult]) 5
    if ("$($got.Status)" -ne 'Success' -or -not $got.Value -or -not $got.Value.Length) { return '' }
    $pair = [object[]]@($got.Value.PSObject.BaseObject, $null)
    [void]$copyBytes.Invoke($null, $pair)
    return [Text.Encoding]::ASCII.GetString([byte[]]$pair[1])
}

# ---------- updating the Flipper app over Bluetooth ----------

$mailFolder = Join-Path $env:LOCALAPPDATA 'Flippy Claude\bluetooth'
$linkFile = Join-Path $PSScriptRoot 'link.txt'
$script:linkSaid = [datetime]::MinValue

# Tells Flippy Claude how the Flipper is connected right now
function Set-LinkFile([string]$how) {
    if (((Get-Date) - $script:linkSaid).TotalSeconds -lt 8 -and $how -eq $script:linkWas) { return }
    $script:linkSaid = Get-Date
    $script:linkWas = $how
    [IO.File]::WriteAllText($linkFile, $how)
}

# The same two jobs over Bluetooth or the cable. The cable only answers when it's told something.
function Send-Line($link, [string]$body) {
    if ($link -is [hashtable]) { Send-Ble $link $body } else { $link.Write((Pack $body)) }
}

function Read-Answer($link) {
    if ($link -is [hashtable]) { return Read-Ble $link }
    if ($link.BytesToRead) { [void]$link.ReadExisting() }
    $link.Write((Pack 'Q,1'))
    $w = [Diagnostics.Stopwatch]::StartNew()
    $text = ''
    while ($w.ElapsedMilliseconds -lt 400 -and $text -notmatch 'PCSCAN') { [Threading.Thread]::Sleep(10); $text += $link.ReadExisting() }
    return $text
}

# How many bytes the Flipper has so far, 'done', 'failed', or nothing if it didn't say
function Get-UpdateState($link) {
    $text = ''
    try { $text = Read-Answer $link } catch { }
    if ($text -match 'V,([01])') { if ($Matches[1] -eq '1') { return 'done' } else { return 'failed' } }
    $all = [regex]::Matches("$text", '(U,(\d+))\*([0-9A-F]{2})')
    if ($all.Count) {
        $m = $all[$all.Count - 1]
        if ((Pack $m.Groups[1].Value).Trim() -eq $m.Value) { return [int]$m.Groups[2].Value }
    }
    return $null
}

function Send-Update($link, [byte[]]$bytes) {
    $md5 = [Security.Cryptography.MD5]::Create()
    $sum = ([BitConverter]::ToString($md5.ComputeHash($bytes)) -replace '-', '').ToLower()
    $piece = 132
    $batch = if ($link -is [hashtable]) { 10 } else { 4 }   # the cable is faster than the Flipper can read
    Send-Line $link "W,$($bytes.Length),$sum"
    $at = 0
    $stuck = 0
    # Wait for it to say it's ready
    foreach ($try in 1..20) {
        $state = Get-UpdateState $link
        if ($null -ne $state) { break }
        Start-Sleep -Milliseconds 150
    }
    if ($null -eq $state) { return "the app on the $(Get-Kind) is too old for this. Update it once with the cable" }
    while ($at -lt $bytes.Length) {
        foreach ($n in 1..$batch) {
            if ($at -ge $bytes.Length) { break }
            $size = [math]::Min($piece, $bytes.Length - $at)
            Send-Line $link ('F,{0},{1}' -f $at, [Convert]::ToBase64String($bytes, $at, $size))
            $at += $size
        }
        # See how far it really got. If something was lost, go back to there.
        $last = -1
        foreach ($try in 1..12) {
            $state = Get-UpdateState $link
            if ($state -eq 'failed') { return "it was cancelled on the $(Get-Kind), or it is full" }
            if ($state -eq $at) { break }
            if ($null -ne $state -and $state -eq $last -and $try -gt 4) { break }
            $last = $state
            Start-Sleep -Milliseconds 40
        }
        if ($state -is [int]) {
            if ($state -lt $at) { $stuck++ } else { $stuck = 0 }
            $at = $state
        } else { $stuck++ }
        if ($stuck -gt 25) { return 'too much was lost on the way' }
        if ($script:icon) { [Windows.Forms.Application]::DoEvents() }
        Set-IconText "PC Scanner: updating the $(Get-Kind) $([int](100 * $at / $bytes.Length))%"
    }
    Send-Line $link 'E,1'
    foreach ($try in 1..60) {
        $state = Get-UpdateState $link
        if ($state -eq 'done') { return 'ok' }
        if ($state -eq 'failed') { return 'the copy did not match, so nothing was changed' }
        Start-Sleep -Milliseconds 200
    }
    return "the $(Get-Kind) did not confirm it"
}

# Tells the Flipper which files are in the new version, so that it can show what changes. First come the
# things that were just updated on this PC, which the installer left a note about.
$partsFiles = @{ Flipper = Join-Path $PSScriptRoot 'pc_scanner_parts.txt'; Cardputer = Join-Path $PSScriptRoot 'pc_scanner_card_parts.txt' }
$doneFile = Join-Path $PSScriptRoot 'installed.txt'

function Send-Parts($link) {
    $kind = Get-Kind
    $partsFile = $partsFiles[$kind]
    if (-not (Test-Path -LiteralPath $partsFile)) { return }
    $rows = @()
    if (Test-Path -LiteralPath $doneFile) {
        $rows += @([IO.File]::ReadAllLines($doneFile) | Where-Object { $_ -match '^[A-Za-z ]{1,19}$' } | Select-Object -First 3 | ForEach-Object { "$_,0,0" })
        Remove-Item -LiteralPath $doneFile
    }
    $rows += @([IO.File]::ReadAllLines($partsFile) | Where-Object { $_ -match '^[\w.]{1,19},\d{1,6},\d{1,5}$' })
    # The most it can show. If there are more, the smallest ones are left out.
    $most = if ($kind -eq 'Flipper') { 20 } elseif ([version]$script:app.Version -ge [version]'8.6') { 31 } else { 24 }
    if ($rows.Count -gt $most) {
        $keep = @($rows | Sort-Object { $size = [int]$_.Split(',')[1]; if ($size) { $size } else { [int]::MaxValue } } -Descending | Select-Object -First $most)
        $rows = @($rows | Where-Object { $_ -in $keep })
    }
    for ($i = 0; $i -lt $rows.Count; $i++) {
        Send-Line $link "U,$i,$($rows.Count),$($rows[$i])"
        Start-Sleep -Milliseconds 15   # the cable is faster than the Flipper can read
    }
}

# Looks for a new version from Flippy Claude and sends it
function Send-Mail($link) {
    $file = Join-Path $mailFolder 'pc_scanner.fap'
    if (-not (Test-Path -LiteralPath $file)) { return }
    $bytes = [IO.File]::ReadAllBytes($file)
    Remove-Item -LiteralPath $file
    Write-Log "sending a new version to the Flipper: $($bytes.Length) bytes"
    $watch = [Diagnostics.Stopwatch]::StartNew()
    try { $answer = Send-Update $link $bytes } catch { $answer = "the connection was lost: $_" }
    Write-Log "update: $answer, after $([int]$watch.Elapsed.TotalSeconds) seconds"
    [IO.File]::WriteAllText((Join-Path $mailFolder 'result.txt'), $answer)
}

# ---------- fixes ----------

$fixNames = @{ 1 = 'restart'; 2 = 'storage settings'; 3 = 'Task Manager'; 4 = 'power settings'; 5 = 'battery settings'; 6 = 'stopping this program'; 7 = 'the new version' }
$script:lastJob = -1

# Looks for a request such as "DO,2,1234*5C". Each request has its own number, so it only runs once.
function Do-Fix([string]$text, [scriptblock]$answer) {
    $all = [regex]::Matches($text, '(DO,(\d),(\d{1,5}))\*([0-9A-F]{2})')
    if (-not $all.Count) { return }
    $m = $all[$all.Count - 1]
    if ((Pack $m.Groups[1].Value).Trim() -ne $m.Value) { return }
    $what = [int]$m.Groups[2].Value
    $job = [int]$m.Groups[3].Value
    if (-not $fixNames.ContainsKey($what)) { return }
    if ($job -eq $script:lastJob) { & $answer "A,$job"; return }

    if ($what -eq 1) {
        # Never twice in a row, whatever goes wrong
        $up = ((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalMinutes
        if ($up -lt 10) { Write-Log 'ignored a restart request: this PC only just started'; return }
    }
    $script:lastJob = $job
    Write-Log "the $(Get-Kind) asked for: $($fixNames[$what])"
    & $answer "A,$job"
    switch ($what) {
        1 {
            Start-Sleep -Seconds 2
            # Without /f, Windows stops and asks if a program has unsaved work
            & "$env:SystemRoot\System32\shutdown.exe" /r /t 0
        }
        2 { Start-Process 'ms-settings:storagesense' }
        3 { Start-Process "$env:SystemRoot\System32\Taskmgr.exe" }
        4 { Start-Process 'ms-settings:powersleep' }
        5 { Start-Process 'ms-settings:batterysaver' }
        6 { $script:stop = $true }
        7 { $script:agreed = $true }
    }
}

# ---------- new versions ----------

$script:newer = $null       # what GitHub has, if it's newer
$script:agreed = $false     # someone said yes
$script:checkTask = $null
$script:checkNext = [datetime]::MinValue
$script:checkedAt = [datetime]::MinValue
$script:offered = ''        # what the Flipper was already asked about since it connected
$script:app = $null         # the app on the Flipper: its version and firmware
$noCheckFile = Join-Path $PSScriptRoot 'no_update_checks.txt'
$agreedFile = Join-Path $PSScriptRoot 'updating.txt'
$appBuilds = @{ 87 = 'pc_scanner_momentum.fap'; 88 = 'pc_scanner_official_unleashed_roguemaster.fap'; 900 = 'pc_scanner_cardputer.bin' }
function Get-Kind { if ($script:app -and $script:app.Api -eq 900) { return 'Cardputer' } return 'Flipper' }

function Show-Note([string]$text) {
    Write-Log $text
    if ($script:icon) { $script:icon.ShowBalloonTip(8000, 'PC Scanner', $text, 'Info') }
}

# Reads what GitHub said. Anything that doesn't look right is ignored.
function Read-Version([string]$json) {
    $j = $json | ConvertFrom-Json
    if ("$($j.version)" -notmatch '^\d{1,3}\.\d{1,3}$' -or "$($j.sha256)" -notmatch '^[0-9a-f]{64}$') { return $null }
    if ([version]$j.version -le [version]$version) { return $null }
    return @{ Version = "$($j.version)"; Sha256 = "$($j.sha256)" }
}

# Asks when the cable is plugged in, without making anything else wait. If it stays plugged in, or it's always on
# Bluetooth, it asks once a day.
$script:checkAsked = $false  # someone clicked "Check for updates now" and wants an answer

# The number at the end makes sure it isn't an old copy from a cache
function Start-Check { return (New-Object Net.WebClient).DownloadStringTaskAsync($source + 'update.json?' + (Get-Date).Ticks) }

# The cable was just plugged in. A loose one can do that over and over, so not more than once a minute.
function Request-Check {
    if (((Get-Date) - $script:checkedAt).TotalSeconds -gt 60) { $script:checkNext = [datetime]::MinValue }
}

function Watch-Version {
    if ($script:game -and -not $script:checkAsked) { return }   # no messages on the PC either while playing
    $asked = $script:checkAsked
    if ($script:checkTask) {
        if (-not $script:checkTask.IsCompleted) { return }
        $task = $script:checkTask
        $script:checkTask = $null
        $script:checkAsked = $false
        if ($task.Status -ne 'RanToCompletion') {
            $script:checkNext = (Get-Date).AddHours(1)
            if ($asked) { Show-Note "Couldn't reach GitHub. Check your internet and try again" }
            return
        }
        $new = Read-Version $task.Result
        if ($asked -and -not $new) { Show-Note "You have the newest version ($version)" }
        if ($asked) { $script:offered = '' }   # so the Flipper asks again too
        if ($new -and ($asked -or -not $script:newer -or $script:newer.Version -ne $new.Version)) {
            $script:newer = $new
            if ($script:updateItem) { $script:updateItem.Text = "Update to $($new.Version)"; $script:updateItem.Visible = $true }
            Show-Note "Version $($new.Version) is ready. Right-click the orange gauge to install it"
        }
        return
    }
    if (-not $asked -and ((Get-Date) -lt $script:checkNext -or (Test-Path -LiteralPath $noCheckFile))) { return }
    $script:checkNext = (Get-Date).AddHours(24)
    $script:checkedAt = Get-Date
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        $script:checkTask = Start-Check
    } catch { $script:checkTask = $null }
}

function Get-Text([string]$name) { return (New-Object Net.WebClient).DownloadString($source + $name + '?' + (Get-Date).Ticks) }
function Get-File([string]$name, [string]$to) { (New-Object Net.WebClient).DownloadFile($source + $name + '?' + (Get-Date).Ticks, $to) }

# Downloads the newest version and checks it. What was newest an hour ago may have been replaced since, so
# it asks again first. Right after a release GitHub can mix up old and new for a bit, so it tries a few times.
function Get-Download([string]$zip) {
    foreach ($try in 1..4) {
        if ($try -gt 1) { Pause-For 15000 }
        $new = Read-Version (Get-Text 'update.json')
        if (-not $new) { continue }
        Get-File 'PC-Scanner-Cardputer.zip' $zip
        $sha = [Security.Cryptography.SHA256]::Create()
        $have = ([BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($zip))) -replace '-', '').ToLower()
        if ($have -eq $new.Sha256) { $script:newer = $new; return $new }
        Write-Log "try ${try}: the download isn't version $($new.Version) yet"
    }
    throw "the download didn't match, so nothing was changed. Try again in a few minutes"
}

# Downloads the new version, checks it, and hands over to its installer. The installer closes this
# program and starts the new one.
function Install-Newer {
    Show-Note "Downloading version $($script:newer.Version)..."
    $folder = Join-Path $PSScriptRoot 'update'
    if (Test-Path -LiteralPath $folder) { Remove-Item -LiteralPath $folder -Recurse -Force }
    [void](New-Item -ItemType Directory -Force $folder)
    $zip = Join-Path $folder 'new.zip'
    $new = Get-Download $zip
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, $folder)
    $installer = Get-ChildItem -LiteralPath $folder -Recurse -Filter 'Installer.ps1' | Select-Object -First 1
    if (-not $installer) { throw 'the download is missing its installer' }
    [IO.File]::WriteAllText($agreedFile, $new.Version)
    Write-Log "installing version $($new.Version)"
    Start-Process powershell.exe -WindowStyle Hidden -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File "' + $installer.FullName + '" -Pc -BeamNG -Zomboid -Update')
    Pause-For 20000
    throw 'the installer did not start'
}

# Remembers which app is on the Flipper
function Read-App([string]$said) {
    $at = $said.LastIndexOf('PCSCAN3')
    if ($at -ge 0 -and $said.Substring($at) -match '^PCSCAN3 \d+ [\d.]+.* new\b') { $script:nameWant = $true }   # it was just opened
    if ($at -ge 0) { $script:mapWant = if ($said.Substring($at) -match ' map([01])') { [int]$Matches[1] } else { -1 }; $script:brakeWant = $said.Substring($at) -match ' brk'; $script:engineWant = $said.Substring($at) -match ' eng\b'; $script:landWant = $said.Substring($at) -match ' land0' }
    if ($at -ge 0 -and $said.Substring($at) -match ' ck(\d{1,2})\.([0-9a-f]{1,4})\b') { try { Save-ZombTicks ([int]$Matches[1]) ([Convert]::ToInt32($Matches[2], 16)) } catch { } }
    if ($said -match 'PCSCAN3 (\d{1,3}) (\d{1,3}\.\d{1,3})\b') { $script:app = @{ Api = [int]$Matches[1]; Version = $Matches[2] } }
}

# The matching app for the Flipper, if the one on it is older than this program
function Get-NewApp {
    if (-not $script:app -or [version]$script:app.Version -ge [version]$appVersion -or -not $appBuilds.ContainsKey($script:app.Api)) { return $null }
    $file = Join-Path $PSScriptRoot $appBuilds[$script:app.Api]
    if (Test-Path -LiteralPath $file) { return $file }
    return $null
}

# Does whatever part of an update is due. Asks on the Flipper first, unless the answer was already yes.
function Step-Update($link) {
    $file = Get-NewApp
    # Someone already agreed to this version, so finish the job by updating the Flipper too
    if (Test-Path -LiteralPath $agreedFile) {
        if ([IO.File]::ReadAllText($agreedFile) -ne $version -or ($script:app -and -not $file)) { Remove-Item -LiteralPath $agreedFile }
        elseif ($file) { $script:agreed = $true }
    }
    if (-not $script:agreed) {
        $what = if ($script:newer) { $script:newer.Version } elseif ($file) { $appVersion }
        if ($what -and $what -ne $script:offered -and -not $script:game) { $script:offered = $what; Send-Line $link "L,$what" }
        return
    }
    $script:agreed = $false
    if ($script:newer) {
        try { Install-Newer } catch { Show-Note "The update didn't work: $_" }
        return
    }
    if (-not $file) { return }
    if (Test-Path -LiteralPath $agreedFile) { Remove-Item -LiteralPath $agreedFile }
    $kind = Get-Kind
    Send-Parts $link
    $answer = Send-Update $link ([IO.File]::ReadAllBytes($file))
    Write-Log "updating the $kind app: $answer"
    if ($answer -eq 'ok') { $script:app = $null; Show-Note "Your $kind has version $appVersion now" }
    else { Show-Note "The $kind app didn't update: $answer" }
}

# ---------- one-time facts ----------

$cs = Get-CimInstance Win32_ComputerSystem
$cpuInfo = @(Get-CimInstance Win32_Processor)[0]
$cards = @(Get-CimInstance Win32_VideoController | Where-Object { $_.Name -notmatch 'Basic|Remote|Virtual|Parsec|Meta' })
$card = $cards | Where-Object { $_.Name -match 'NVIDIA' } | Select-Object -First 1
if (-not $card) { $card = $cards | Where-Object { $_.Name -match 'AMD|Radeon' } | Select-Object -First 1 }
if (-not $card) { $card = $cards | Select-Object -First 1 }

$nvidia = $null
$found = Get-Command nvidia-smi.exe
if ($found) { $nvidia = $found.Source }
elseif (Test-Path "$env:ProgramFiles\NVIDIA Corporation\NVSMI\nvidia-smi.exe") {
    $nvidia = "$env:ProgramFiles\NVIDIA Corporation\NVSMI\nvidia-smi.exe"
}

$script:monitor = $null    # which sensor program is used, if any
$script:tempFound = @(0) * 9
$script:monitorCheck = 0
$script:tempFrom = 'not available'

# ---------- sensors ----------

function Pick-Temp($pairs, $patterns) {
    foreach ($pattern in $patterns) {
        $hit = @($pairs | Where-Object { $_.Name -match $pattern -and $_.Value -gt 5 -and $_.Value -lt 125 })
        if ($hit.Count) { return ($hit | Measure-Object Value -Maximum).Maximum }
    }
    return $null
}

function Add-Sensors($node, $list) {
    if ($node.Value -match '^([\d.,]+)\s*[^\s\w]?[^\s\d]{0,2}C$') {
        $list.Add([pscustomobject]@{ Name = $node.Text; Value = [double]($Matches[1] -replace ',', '.') })
    }
    foreach ($child in $node.Children) { Add-Sensors $child $list }
}

# ---------- where temperatures come from ----------

# Windows doesn't let a normal program read the CPU's own sensor. PC Scanner Temps, which comes along with
# this, can if you turn it on. So can programs like these, and they share what they read. PC Scanner looks for all of them and uses the first one that has the CPU's temperature.
$tempNames = 'LibreHardware', 'HWiNFO', 'Core Temp', 'Afterburner', 'AIDA64', 'GPU-Z', 'HP or Dell', 'Windows', 'PC Scanner Temps'
$tempPrograms = 'hardwaremonitor', '^hwinfo', '^core ?temp', '^msiafterburner', '^aida64', '^gpu-?z'
$tempTips = @(
    'LibreHardwareMonitor is open, but not sharing. Turn on Options > Remote Web Server > Run',
    'HWiNFO is open, but not sharing. Turn on Shared Memory Support in its settings',
    'Core Temp is open, but PC Scanner could not read it. Try starting it again',
    'MSI Afterburner is open, but not reading the CPU. Turn on CPU temperature in Settings > Monitoring',
    'AIDA64 is open, but not sharing. Turn on shared memory in Preferences > External Applications',
    'GPU-Z is open, but does not have the CPU temperature'
)
$cpuNames = '^CPU Package$', '^CPU \(Tctl/Tdie\)', 'Tctl', 'Tdie', '^CPU Die', 'Core Max', '^CPU Diode$', '^CPU temperature$', '^CPU$', '^CPU Core', '^CPU ?\d* temperature$', '^Processor'
$gpuNames = '^GPU temperature$', '^GPU Core', '^GPU Diode$', '^GPU$', '^GPU ?\d* temperature$'

# A copy of the memory another program shares, or nothing if it isn't there
function Read-Shared([string[]]$names) {
    foreach ($name in $names) {
        $map = $null; $view = $null
        try {
            $map = [IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting($name, [IO.MemoryMappedFiles.MemoryMappedFileRights]::Read)
            $view = $map.CreateViewStream(0, 0, [IO.MemoryMappedFiles.MemoryMappedFileAccess]::Read)
            $bytes = New-Object byte[] ([math]::Min($view.Length, 4194304))
            $have = 0
            while ($have -lt $bytes.Length -and ($n = $view.Read($bytes, $have, $bytes.Length - $have)) -gt 0) { $have += $n }
            return , $bytes
        } catch { } finally { if ($view) { $view.Dispose() }; if ($map) { $map.Dispose() } }
    }
    return $null
}

function Get-Letters([byte[]]$b, [int]$at, [int]$size) {
    $end = [Array]::IndexOf($b, [byte]0, $at, $size)
    return [Text.Encoding]::Default.GetString($b, $at, $(if ($end -lt 0) { $size } else { $end - $at })).Trim()
}

function New-Temp([string]$name, [double]$value, [bool]$fahrenheit) {
    [pscustomobject]@{ Name = $name; Value = $(if ($fahrenheit) { ($value - 32) / 1.8 } else { $value }) }
}

# Every temperature one of the programs has, by its place in $tempNames
function Read-Source([int]$n) {
    switch ($n) {
        0 {
            foreach ($space in 'LibreHardwareMonitor', 'OpenHardwareMonitor') {
                $s = Get-CimInstance -Namespace "root/$space" -ClassName Sensor -Filter "SensorType='Temperature'"
                if ($s) { return $s }
            }
            $json = $null
            try { $json = Invoke-RestMethod 'http://127.0.0.1:8085/data.json' -TimeoutSec 1 } catch { }
            if ($json) {
                $list = New-Object 'System.Collections.Generic.List[object]'
                Add-Sensors $json $list
                return $list
            }
        }
        1 {
            $b = Read-Shared 'Global\HWiNFO_SENS_SM2'
            if (-not $b -or $b.Length -lt 44 -or [Text.Encoding]::ASCII.GetString($b, 0, 4) -ne 'HWiS') { return }
            $from = [BitConverter]::ToUInt32($b, 32); $size = [BitConverter]::ToUInt32($b, 36); $count = [BitConverter]::ToUInt32($b, 40)
            if ($size -lt 316 -or $count -gt 5000) { return }
            for ($i = 0; $i -lt $count; $i++) {
                $at = $from + $i * $size
                if ($at + $size -gt $b.Length) { break }
                if ([BitConverter]::ToUInt32($b, $at) -ne 1) { continue }
                New-Temp (Get-Letters $b ($at + 12) 128) ([BitConverter]::ToDouble($b, $at + 284)) ((Get-Letters $b ($at + 268) 16) -match 'F$')
            }
        }
        2 {
            $b = Read-Shared 'CoreTempMappingObjectEx', 'Global\CoreTempMappingObjectEx', 'CoreTempMappingObject', 'Global\CoreTempMappingObject'
            if (-not $b -or $b.Length -lt 2686) { return }
            $chips = [math]::Max(1, [BitConverter]::ToUInt32($b, 1540))
            $cores = [BitConverter]::ToUInt32($b, 1536) * $chips
            if ($cores -lt 1 -or $cores -gt 256) { return }
            for ($i = 0; $i -lt $cores; $i++) {
                $t = [BitConverter]::ToSingle($b, 1544 + 4 * $i)
                if ($b[2685]) { # how far it is from the limit
                    $limit = [BitConverter]::ToUInt32($b, 1024 + 4 * [math]::Floor($i * $chips / $cores))
                    if ($limit -lt 50) { continue }
                    if ($b[2684]) { $t /= 1.8 }
                    New-Temp "CPU Core $i" ($limit - $t) $false
                } else { New-Temp "CPU Core $i" $t ([bool]$b[2684]) }
            }
        }
        3 {
            $b = Read-Shared 'MAHMSharedMemory', 'Global\MAHMSharedMemory'
            if (-not $b -or $b.Length -lt 32 -or [BitConverter]::ToUInt32($b, 0) -ne 0x4D41484D) { return }
            $from = [BitConverter]::ToUInt32($b, 8); $count = [BitConverter]::ToUInt32($b, 12); $size = [BitConverter]::ToUInt32($b, 16)
            if ($size -lt 1304 -or $count -gt 1000) { return }
            for ($i = 0; $i -lt $count; $i++) {
                $at = $from + $i * $size
                if ($at + $size -gt $b.Length) { break }
                $name = Get-Letters $b $at 260
                if ($name -match 'temperature$') { New-Temp $name ([BitConverter]::ToSingle($b, $at + 1300)) ((Get-Letters $b ($at + 260) 260) -match 'F$') }
            }
        }
        4 {
            $b = Read-Shared 'AIDA64_SensorValues', 'Global\AIDA64_SensorValues'
            if (-not $b) { return }
            foreach ($m in [regex]::Matches((Get-Letters $b 0 $b.Length), '<temp>.*?<label>(.*?)</label>\s*<value>\s*([\d.,]+)')) {
                New-Temp $m.Groups[1].Value ([double]::Parse($m.Groups[2].Value.Replace(',', '.'), [Globalization.CultureInfo]::InvariantCulture)) $false
            }
        }
        5 {
            $b = Read-Shared 'GPUZShMem', 'Global\GPUZShMem'
            if (-not $b -or $b.Length -lt 131084 + 128 * 540) { return }
            for ($i = 0; $i -lt 128; $i++) {
                $at = 131084 + $i * 540
                $name = ([Text.Encoding]::Unicode.GetString($b, $at, 512) -split "`0")[0].Trim()
                if ($name -match 'temperature') { New-Temp $name ([BitConverter]::ToDouble($b, $at + 532)) (([Text.Encoding]::Unicode.GetString($b, $at + 512, 16) -split "`0")[0] -match 'F$') }
            }
        }
        6 {
            # Office PCs from these two can share their sensors by themselves
            if ($cs.Manufacturer -match '^(HP|Hewlett)') { $list = Get-CimInstance -Namespace 'root/HP/InstrumentedBIOS' -ClassName HPBIOS_BIOSNumericSensor }
            elseif ($cs.Manufacturer -match '^Dell') { $list = Get-CimInstance -Namespace 'root/dcim/sysman' -ClassName DCIM_NumericSensor }
            else { return }
            foreach ($s in $list) {
                $name = "$($s.ElementName) $($s.Name) $($s.Description)"
                if ($s.BaseUnits -notin 2, 3 -or $name -notmatch '\b(CPU|Processor)\b') { continue }
                New-Temp 'CPU temperature' ($s.CurrentReading * [math]::Pow(10, [int]$s.UnitModifier)) ($s.BaseUnits -eq 3)
            }
        }
    }
}

# PC Scanner Temps already worked out which one is right. Nothing if it stopped, or was just writing.
function Read-OwnTemps {
    foreach ($try in 1..3) {
        $b = Read-Shared 'Global\PCScannerTemps'
        if (-not $b) { return $null }
        $lines = (Get-Letters $b 0 $b.Length) -split "`n"
        if ($lines[0] -match '^PCST1 (\d+)$' -and $lines -ccontains "END $($Matches[1])") {
            $f = $lines[1].Split('|')
            $num = { param($t) $v = 0.0; if ([double]::TryParse($t, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$v) -and $v -gt 5 -and $v -lt 125) { $v } }
            $age = ([datetime]::UtcNow - [datetime]'1970-01-01').TotalSeconds - [long]$f[0]
            if ([math]::Abs($age) -gt 15) { return $null }
            return @{ Cpu = (& $num $f[1]); Gpu = (& $num $f[2]); From = $tempNames[8] }
        }
        Start-Sleep -Milliseconds 5
    }
    return $null
}

# The CPU and graphics temperature from one of them, if it has them
function Read-Temps([int]$n) {
    if ($n -eq 8) { return Read-OwnTemps }
    $pairs = @(Read-Source $n)
    if (-not $pairs.Count) { return $null }
    return @{ Cpu = Pick-Temp $pairs $cpuNames; Gpu = Pick-Temp $pairs $gpuNames; From = $tempNames[$n] }
}

# Goes through all of them. What it found is one number each: 0 isn't there, 1 works, 2 is open but
# doesn't share the CPU temperature, 3 (Windows only) gives a made-up number.
function Find-Temps {
    $best = $null; $second = $null   # the second one only knows the graphics card
    $running = @(Get-Process | ForEach-Object { $_.ProcessName } | Select-Object -Unique)
    foreach ($n in 8, 0, 1, 2, 3, 4, 5, 6) {
        $script:tempFound[$n] = 0
        $open = $n -gt 5 -or @($running -match $tempPrograms[$n]).Count
        if (-not $open) { continue }
        $t = Read-Temps $n
        if ($t -and $t.Cpu) { $script:tempFound[$n] = 1 } elseif ($n -le 5) { $script:tempFound[$n] = 2 }
        if ($t -and $t.Cpu) { if ($null -eq $best) { $best = $n } } elseif ($t -and $t.Gpu -and $null -eq $second) { $second = $n }
    }
    if ($null -ne $best) { return $best }
    return $second
}

# Reads the one that's in use, and looks for another one now and then if there's none
function Read-Monitor {
    if ($null -eq $script:monitor) {
        if ($script:monitorCheck -gt 0) { $script:monitorCheck--; return $null }
        $script:monitorCheck = 30
        $script:monitor = Find-Temps
        if ($null -eq $script:monitor) { return $null }
    }
    $t = Read-Temps $script:monitor
    if (-not $t -or (-not $t.Cpu -and -not $t.Gpu)) { $script:monitor = $null; $script:monitorCheck = 0; return $null }
    # Without the CPU, keep looking for something better
    if (-not $t.Cpu -and $script:monitorCheck-- -le 0) { $script:monitorCheck = 30; $script:monitor = Find-Temps }
    return $t
}

# Many desktops have a "thermal zone" that isn't the CPU at all: it says 28 degrees all day long, whatever
# the CPU does. So a zone only counts once it has moved, and not if it stays cool while the CPU works hard.
$zoneSeen = @{}
function Test-Zone([string]$name, [double]$t, $use) {
    $z = $zoneSeen[$name]
    if (-not $z) { $z = $zoneSeen[$name] = @{ Low = $t; High = $t; Odd = 0 } }
    if ($t -lt $z.Low) { $z.Low = $t }
    if ($t -gt $z.High) { $z.High = $t }
    if ($t -ge 40) { $z.Odd = 0 } elseif ($use -ge 50 -and $z.Odd -lt 10) { $z.Odd++ }
    return $z.High - $z.Low -ge 1 -and $z.Odd -lt 10
}

# Windows' own sensors: 0 none, 1 good, 3 made up. The first number is the temperature.
function Read-Zones($use) {
    $some = 0
    $good = foreach ($z in Get-CimInstance Win32_PerfFormattedData_Counters_ThermalZoneInformation) {
        $t = if ($z.HighPrecisionTemperature) { $z.HighPrecisionTemperature / 10 - 273.15 } else { $z.Temperature - 273.15 }
        if ($t -gt 15 -and $t -lt 115) { $some = 3; if (Test-Zone $z.Name $t $use) { $t } }
    }
    if ($good) { return ($good | Measure-Object -Maximum).Maximum, 1 }
    return $null, $some
}

# Looks at everything once when PC Scanner starts. The busy work in between makes a real sensor move.
function Start-TempScan {
    $script:monitor = Find-Temps
    $script:monitorCheck = 30
    foreach ($i in 1..4) {
        $z = Read-Zones 0
        if ($z[1] -ne 3) { break }
        $w = [Diagnostics.Stopwatch]::StartNew()
        while ($w.ElapsedMilliseconds -lt 400) { [void][math]::Sqrt(12345.678) }
    }
    $script:tempFound[7] = $z[1]
}

# For the start-up screen on the Flipper: which one it is, and how it hands over the temperatures
$tempWays = 'LibreHardware web', 'HWiNFO memory', 'Core Temp memory', 'Afterburner memory', 'AIDA64 memory', 'GPU-Z memory', 'HP or Dell WMI', 'Windows ACPI', 'PC Scanner Temps'
function Get-TempLine {
    $n = [Array]::IndexOf($tempNames, ("$script:tempFrom" -split ' \(')[0])
    return 'Q,' + $(if ($n -ge 0) { $tempWays[$n] } else { '-' })
}

# What the graphics card did before it fell asleep. It's kept in a file, because it can sleep for days.
$gpuFile = Join-Path $PSScriptRoot 'gpu_last.txt'
$script:gpuTemp = 0; $script:gpuUse = 0
$script:gpuSaved = try { [IO.File]::ReadAllText($gpuFile) } catch { '' }
if ($script:gpuSaved -match '^(\d{1,3}),(\d{1,3})$') { $script:gpuTemp = [int]$Matches[1]; $script:gpuUse = [int]$Matches[2] }

function Set-GpuLast($r) {
    if ($r.GpuTemp -gt 0) { $script:gpuTemp = [int]$r.GpuTemp }
    if ($r.Gpu -ge 1) { $script:gpuUse = [int]$r.Gpu }
    $now = "$($script:gpuTemp),$($script:gpuUse)"
    # Only written once it's asleep, so not every second
    if ($r.GpuTemp -gt 0 -or $now -eq $script:gpuSaved -or -not $script:gpuTemp) { return }
    $script:gpuSaved = $now
    try { [IO.File]::WriteAllText($gpuFile, $now) } catch { }
}

function Get-GpuLine { return "g,$($script:gpuTemp),$($script:gpuUse)" }

# For the log: what each of them said
function Get-TempReport {
    $words = 'not here', 'works', 'open, but no CPU temperature', 'made up, never changes'
    $from = if ($script:tempFound[0..6 + 8] -contains 1) { $tempNames[$script:monitor] } elseif ($script:tempFound[7] -eq 1) { 'Windows' } else { 'nothing' }
    $list = foreach ($n in 8, 0, 1, 2, 3, 4, 5, 6, 7) { if ($script:tempFound[$n]) { "$($tempNames[$n]): $($words[$script:tempFound[$n]])" } }
    return "CPU temperature from ${from}$(if ($list) { ' | ' + ($list -join ' | ') })"
}

# What to do about it, if there's no CPU temperature
function Get-TempTip {
    if ($script:tempFound -contains 1) { return '' }
    foreach ($n in 0..5) { if ($script:tempFound[$n] -eq 2) { return $tempTips[$n] } }
    return 'Windows does not know the real CPU temperature on this PC. Right-click the orange gauge and pick Real temperatures to fix that'
}

$script:slow = @{}   # things that barely change, read every 5th time
$script:timing = ''
function Mark($name) {
    $script:timing += "$name=$($script:watch.ElapsedMilliseconds) "
    $script:watch.Restart()
}

# Keeps one nvidia-smi running that prints a line every second. Much lighter than starting it
# again each time.
$script:smi = $null
$script:smiTask = $null
$script:smiLine = ''
$script:smiAge = [Diagnostics.Stopwatch]::StartNew()

function Stop-Nvidia {
    if ($script:smi) { try { if (-not $script:smi.HasExited) { $script:smi.Kill() } } catch { } }
    $script:smi = $null
    $script:smiLine = ''
}

function Read-Nvidia {
    if (-not $script:smi -or $script:smi.HasExited) {
        $i = New-Object Diagnostics.ProcessStartInfo $nvidia, '--query-gpu=utilization.gpu,temperature.gpu,power.draw,memory.used,memory.total,fan.speed --format=csv,noheader,nounits --id=0 --loop=1'
        $i.UseShellExecute = $false
        $i.CreateNoWindow = $true
        $i.RedirectStandardOutput = $true
        $script:smi = [Diagnostics.Process]::Start($i)
        $script:smiTask = $script:smi.StandardOutput.ReadLineAsync()
        [void]$script:smiTask.Wait(3000)
    }
    foreach ($n in 1..20) {
        if (-not $script:smiTask.IsCompleted) { break }
        if ($script:smiTask.Result) { $script:smiLine = $script:smiTask.Result; $script:smiAge.Restart() }
        $script:smiTask = $script:smi.StandardOutput.ReadLineAsync()
    }
    if ($script:smiAge.Elapsed.TotalSeconds -gt 10) { Stop-Nvidia }
    return $script:smiLine
}

function Read-All([int]$tick) {
    $script:timing = ''
    $script:watch = [Diagnostics.Stopwatch]::StartNew()
    $r = @{}
    $now = $tick % 5 -eq 0
    $p = Get-CimInstance Win32_PerfFormattedData_Counters_ProcessorInformation -Filter "Name='_Total'"
    if ($p) {
        $use = $p.PercentProcessorUtility
        if ($null -eq $use) { $use = $p.PercentProcessorTime }
        $r.Cpu = [math]::Min(100, [double]$use)
        if ($p.PercentProcessorPerformance -and $cpuInfo.MaxClockSpeed) {
            $r.Mhz = $cpuInfo.MaxClockSpeed * $p.PercentProcessorPerformance / 100
        }
    } else { $r.Cpu = (Get-CimInstance Win32_Processor | Measure-Object LoadPercentage -Average).Average }

    Mark 'cpu'
    $os = Get-CimInstance Win32_OperatingSystem -Property TotalVisibleMemorySize, FreePhysicalMemory, LastBootUpTime, NumberOfProcesses
    $total = [double]$os.TotalVisibleMemorySize; $free = [double]$os.FreePhysicalMemory
    if ($total) {
        $r.Ram = 100 * ($total - $free) / $total
        $r.RamUsed = ($total - $free) / 104857.6
        $r.RamTotal = $total / 104857.6
    }
    $r.Uptime = ((Get-Date) - $os.LastBootUpTime).TotalMinutes
    $r.Procs = $os.NumberOfProcesses

    Mark 'memory'
    # Disk one second, network the next
    if ($tick % 2 -eq 0) {
        $disks = @(Get-CimInstance Win32_PerfFormattedData_PerfDisk_PhysicalDisk | Where-Object { $_.Name -ne '_Total' })
        if ($disks.Count) { $script:slow.DiskBusy = 100 - ($disks | Measure-Object PercentIdleTime -Minimum).Minimum }
    }
    $r.DiskBusy = $script:slow.DiskBusy
    if ($now) {
        $c = Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='$env:SystemDrive'"
        if ($c.Size) { $script:slow.DiskFull = 100 * ($c.Size - $c.FreeSpace) / $c.Size }
        $bat = @(Get-CimInstance Win32_Battery)[0]
        $script:slow.Battery = if ($bat) { [math]::Min(100, $bat.EstimatedChargeRemaining) } else { $None }
    }
    $r.DiskFull = $script:slow.DiskFull
    $r.Battery = $script:slow.Battery
    Mark 'disk'

    # The busiest adapter. Adding them up would count VPN traffic twice.
    if ($tick % 2 -eq 1 -or $tick -eq 0) {
        $net = Get-CimInstance Win32_PerfFormattedData_Tcpip_NetworkInterface
        if ($net) {
            $script:slow.Down = ($net | Measure-Object BytesReceivedPersec -Maximum).Maximum / 1024
            $script:slow.Up = ($net | Measure-Object BytesSentPersec -Maximum).Maximum / 1024
        }
    }
    $r.Down = $script:slow.Down
    $r.Up = $script:slow.Up
    Mark 'network'
    # GPU: NVIDIA's own tool if there is one, otherwise the counters Task Manager uses
    if ($nvidia) {
        $line = Read-Nvidia
        $f = @("$line" -split ',\s*')
        if ($f.Count -ge 6) {
            $n = @(foreach ($x in $f) {
                $d = 0.0
                if ([double]::TryParse($x, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$d)) { $d } else { [double]$None }
            })
            if ($n[0] -ge 0) { $r.Gpu = $n[0] } elseif ($n[2] -lt 15) { $r.Gpu = 0 }   # N/A while the card is asleep
            # A sleeping laptop card gives an old or made-up temperature, so don't pass that on
            $asleep = $n[0] -le 0 -and $n[2] -ge 0 -and $n[2] -lt 5 -and $n[3] -lt 100
            $r.GpuTemp = if ($asleep) { $None } else { $n[1] }
            $r.Watts = $n[2]; $r.Fan = $n[5]
            if ($n[4] -gt 0) { $r.VramUsed = $n[3] / 102.4; $r.VramTotal = $n[4] / 102.4 }
        }
    }
    if ($null -eq $r.Gpu) {
        $sum = @{}
        foreach ($e in Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter 'UtilizationPercentage > 0') {
            if ($e.Name -match '(luid_.+?_phys_\d+_eng_\d+)') { $sum[$Matches[1]] += [double]$e.UtilizationPercentage }
        }
        $r.Gpu = 0
        if ($sum.Count) { $r.Gpu = [math]::Min(100, ($sum.Values | Measure-Object -Maximum).Maximum) }
    }

    Mark 'gpu'
    # CPU temperature: a sensor program if one is running, otherwise the PC's own thermal zone
    $m = Read-Monitor
    if ($m -and $m.Cpu) { $r.CpuTemp = $m.Cpu; $script:tempFrom = $m.From }
    else {
        $z = Read-Zones $r.Cpu
        $script:tempFound[7] = $z[1]
        if ($z[1] -eq 1) { $r.CpuTemp = $z[0] }
        $script:tempFrom = switch ($z[1]) { 1 { 'Windows (approximate)' } 3 { 'not available, the one Windows has never changes' } default { 'not available' } }
    }
    if ($null -eq $r.GpuTemp -and $m -and $m.Gpu) { $r.GpuTemp = $m.Gpu }
    Mark 'temps'
    return $r
}

# Same order as the app expects
$order = 'Cpu', 'CpuTemp', 'Gpu', 'GpuTemp', 'Ram', 'RamUsed', 'RamTotal', 'DiskBusy', 'DiskFull', 'Down', 'Up',
    'Mhz', 'Watts', 'VramUsed', 'VramTotal', 'Fan', 'Uptime', 'Battery', 'Procs'

function Show($r, $status) {
    $w = { param($v, $u) if ($null -eq $v -or $v -lt 0) { '--' } else { '{0:N0}{1}' -f $v, $u } }
    $text = "CPU $(& $w $r.Cpu '%') $(& $w $r.CpuTemp 'C') | GPU $(& $w $r.Gpu '%') $(& $w $r.GpuTemp 'C') | RAM $(& $w $r.Ram '%') | $status"
    Write-Host ("`r" + $text.PadRight(100).Substring(0, 100)) -NoNewline
}

$logFile = Join-Path $PSScriptRoot 'PC_Scanner_log.txt'
function Write-Log($text) { Add-Content -Path $logFile -Value ('{0:HH:mm:ss} {1}' -f (Get-Date), $text) }

# ---------- the laptop's battery ----------

# Desktops can have a battery too: the backup box they're plugged into. That isn't a laptop.
function Test-Laptop {
    try {
        if ($cs.PCSystemType -eq 2) { return $true }
        $types = @((Get-CimInstance Win32_SystemEnclosure).ChassisTypes)
        return -not @($types | Where-Object { $_ -in 3, 4, 5, 6, 7, 13, 15, 16, 17, 23, 24, 35, 36 }).Count
    } catch { return $true }
}

$script:laptop = $null       # not looked yet
$script:cellExtra = $null
$script:cell = @{ Plugged = $null; Rate = $null }

# What Windows says about it, or nothing if there's no battery. Rate is in mW, and below 0 while it's draining.
function Read-Cell {
    if ($null -eq $script:laptop) {
        $script:laptop = Test-Laptop
        try { Add-Type -AssemblyName System.Windows.Forms } catch { }
        try { [void][Windows.Devices.Power.Battery, Windows.Devices.Power, ContentType = WindowsRuntime]; $script:cellApi = $true } catch { $script:cellApi = $false }
        $script:cellExtra = @{ Volts = -1; Cycles = -1; Next = 0 }
    }
    if (-not $script:laptop) { return $null }
    $w = [Windows.Forms.SystemInformation]::PowerStatus
    if (([int]$w.BatteryChargeStatus -band 128) -or $w.BatteryLifePercent -gt 1) { return $null }   # 128 is no battery
    $c = @{ Percent = [int][math]::Round(100 * $w.BatteryLifePercent); Online = "$($w.PowerLineStatus)" -ne 'Offline'; Charging = [bool]([int]$w.BatteryChargeStatus -band 8)
        Seconds = [int]$w.BatteryLifeRemaining; Rate = $null; Now = $null; Full = $null; Design = $null }
    if ($script:cellApi) {
        try {
            $b = [Windows.Devices.Power.Battery]::AggregateBattery.GetReport()
            $c.Rate = $b.ChargeRateInMilliwatts; $c.Now = $b.RemainingCapacityInMilliwattHours; $c.Full = $b.FullChargeCapacityInMilliwattHours; $c.Design = $b.DesignCapacityInMilliwattHours
            if ("$($b.Status)" -eq 'Charging') { $c.Charging = $true }
        } catch { $script:cellApi = $false; Write-Log "battery: $_" }
    }
    # These don't change fast, and not every laptop has them
    $x = $script:cellExtra
    if (--$x.Next -lt 0) {
        $x.Next = 11
        try { $x.Volts = [int](@(Get-CimInstance -Namespace root/wmi -ClassName BatteryStatus -ErrorAction Stop)[0].Voltage / 100) } catch { $x.Next = 100000 }
        try { $x.Cycles = [int](@(Get-CimInstance -Namespace root/wmi -ClassName BatteryCycleCount -ErrorAction Stop)[0].CycleCount) } catch { }
    }
    $c.Volts = $x.Volts; $c.Cycles = $x.Cycles
    return $c
}

# The line for the app: state, %, watts, minutes left, Wh in it, Wh when full, Wh when new, volts, cycles, minutes since the charger
# went in or out, and how many % that was. States: 1 charging, 2 on battery, 3 full, 4 plugged in but not charging, 5 draining anyway.
function Get-CellLine($c, [datetime]$now) {
    if (-not $c) { return 'o,0' }
    $s = $script:cell
    # Some batteries count in percent instead of mWh. Those numbers mean nothing.
    $real = $c.Full -gt 3000 -and $c.Now -ge 0
    $rate = if ($null -ne $c.Rate -and [math]::Abs($c.Rate) -lt 400000) { [double]$c.Rate } else { $null }
    $state = if (-not $c.Online) { 2 } elseif ($rate -lt -1000) { 5 } elseif ($c.Charging -and $c.Percent -lt 100) { 1 } elseif ($c.Percent -ge 98) { 3 } else { 4 }
    if ($s.Plugged -ne $c.Online) { $s.Plugged = $c.Online; $s.Since = $now; $s.SincePercent = $c.Percent }
    if ($s.State -ne $state) { $s.State = $state; $s.Began = $now; $s.BeganPercent = $c.Percent; $s.Rate = $null }
    # The power jumps around, so the time left goes by the average of the last few minutes
    if ($rate) {
        if ($null -eq $s.Rate) { $s.Rate = $rate }
        else { $s.Rate += ($rate - $s.Rate) * (1 - [math]::Exp(-($now - $s.Last).TotalSeconds / 120)) }
    }
    $s.Last = $now
    $age = ($now - $s.Began).TotalMinutes; $moved = [math]::Abs($c.Percent - $s.BeganPercent)
    $left = $null
    if ($state -in 1, 2, 5) {
        if ($real -and $s.Rate -and ($s.Rate -gt 0) -eq ($state -eq 1)) {
            if ($age -ge 0.25) {
                # Charging slows down near the end, so that last part counts for more
                $left = if ($state -eq 1) { $top = 0.8 * $c.Full; 60 * ([math]::Max(0, $top - $c.Now) + 1.5 * [math]::Max(0, $c.Full - [math]::Max($top, $c.Now))) / $s.Rate } else { 60 * $c.Now / -$s.Rate }
            }
        } elseif ($moved -ge 2 -and $age -gt 1) { $left = $age / $moved * $(if ($state -eq 1) { 100 - $c.Percent } else { $c.Percent }) }
        elseif ($state -eq 2 -and $c.Seconds -gt 0) { $left = $c.Seconds / 60 }
    }
    if ($null -eq $left -or $left -gt 5999) { $left = -1 }
    $wh = { param($v) if ($real -and $v -gt 0) { [int][math]::Min(9999, $v / 100) } else { -1 } }
    $watts = if ($rate) { [int][math]::Min(9999, [math]::Abs($rate) / 100) } else { -1 }
    'o,' + (($state, $c.Percent, $watts, [int]$left, (& $wh $c.Now), (& $wh $c.Full), (& $wh $c.Design), [int]$c.Volts, [int]$c.Cycles, [int][math]::Min(5999, [math]::Floor(($now - $s.Since).TotalMinutes)), ($c.Percent - $s.SincePercent)) -join ',')
}

# ---------- game mode ----------

$gameReady = $false
try {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class FrontWindow {
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, int process);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageNameW(IntPtr handle, uint flags, StringBuilder name, ref int size);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    [StructLayout(LayoutKind.Sequential)] struct LastInput { public uint Size; public uint Time; }
    [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref LastInput info);
    [DllImport("kernel32.dll")] static extern uint GetTickCount();
    // Seconds since the mouse or keyboard was last used. Windows only gives the time, not what was pressed.
    public static int IdleSeconds() {
        LastInput info = new LastInput();
        info.Size = 8;
        if (!GetLastInputInfo(ref info)) return -1;
        return (int)(unchecked(GetTickCount() - info.Time) / 1000);
    }
    public static int Id() {
        int process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), out process);
        return process;
    }
    // 0x1000 is the smallest permission there is: enough for the file name and nothing else
    public static string PathOf(int process) {
        IntPtr handle = OpenProcess(0x1000, false, process);
        if (handle == IntPtr.Zero) return "";
        StringBuilder name = new StringBuilder(1024);
        int size = name.Capacity;
        bool ok = QueryFullProcessImageNameW(handle, 0, name, ref size);
        CloseHandle(handle);
        return ok ? name.ToString() : "";
    }
}
'@
    $gameReady = $true
} catch { }

$script:game = $null       # the game that's open now
$script:recap = $null      # what to say about the last one
$script:frontWas = 0
$script:frontName = ''
$script:frontSince = Get-Date
$script:watched = Get-Date
$robloxLogs = Join-Path $env:LOCALAPPDATA 'Roblox\logs'
$script:roblox = @{ File = ''; At = 0; In = $false }
$script:gameNumber = Get-Random -Minimum 1 -Maximum 900000

# The game's name if this file belongs to a game, otherwise nothing
function Get-GameName([string]$path) {
    if (-not $path) { return '' }
    $file = ($path -split '\\')[-1] -replace '\.[^.]*$', ''
    if ($file -match 'launcher|crash|wallpaper|^vr(server|monitor|compositor)|unins|setup|redist|helper|studio|^steam|config') { return '' }
    if ($file -match '^RobloxPlayer') { return 'Roblox' }
    if ($file -match '^Minecraft') { return 'Minecraft' }
    if ($path -match '\\(steamapps\\common|Epic Games|XboxGames|Riot Games|GOG Galaxy\\Games|EA Games)\\([^\\]+)\\') {
        $name = $Matches[2]
        if ($name -eq 'Counter-Strike Global Offensive') { $name = 'Counter-Strike 2' }
        if ($name -eq 'ProjectZomboid') { $name = 'Project Zomboid' }
        if ($name -match '^(wallpaper_engine|Launcher|SteamVR|Steamworks Shared|Riot Client)$') { return '' }
        $name = ($name -replace '[^\x20-\x7E]', '' -replace '[*,]', '' -replace '\s+', ' ').Trim()
        return $name.Substring(0, [math]::Min(21, $name.Length))
    }
    return ''
}

function Stop-Game {
    $g = $script:game
    $script:game = $null
    $minutes = [int][math]::Floor($g.Played / 60)
    Write-Log "game closed: $($g.Name), $minutes minutes, $($g.Count) readings"
    $trip = $script:trip
    $script:trip = $null
    $zombs = $script:zombTrip
    $script:zombTrip = $null
    if ($minutes -lt 1) { return }
    $average = { param($sum) if ($g.Count) { [int]($sum / $g.Count) } else { $None } }
    $script:gameNumber++
    $script:recap = @{
        Left = 3
        Until = (Get-Date).AddMinutes(10)
        Line = 'R,' + ((@($script:gameNumber, $minutes, $g.CpuTemp, $g.GpuTemp, (& $average $g.Cpu), (& $average $g.Gpu), $g.Watts) + $g.Name) -join ',')
    }
    if ($trip -and $trip.Secs -ge 5) { $script:recap.Trip = @(Get-TripLines $trip $script:gameNumber) }
    if ($g.Name -eq 'Project Zomboid' -and $zombs -and $zombs.Looks -ge 40) { $script:recap.Trip = @(Get-ZombTripLines $zombs $script:gameNumber) }
}

# Is a Roblox game really going? Roblox writes a line each time one is joined or left.
function Test-Roblox {
    $s = $script:roblox
    $file = Get-ChildItem -LiteralPath $robloxLogs -Filter '*_Player_*.log' -File | Where-Object { $_.Name -notmatch 'CrashHandler' } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $file) { return $false }
    if ($file.FullName -ne $s.File) { $s.File = $file.FullName; $s.At = 0; $s.In = $false }
    $stream = $null
    try {
        # Roblox is still writing to it, so share it
        $stream = New-Object IO.FileStream $s.File, 'Open', 'Read', 'ReadWrite, Delete'
        if ($stream.Length -lt $s.At) { $s.At = 0; $s.In = $false }
        # Only the new part, or the end of it if it's huge
        $from = [math]::Max($s.At, $stream.Length - 4MB)
        [void]$stream.Seek($from, 'Begin')
        $bytes = New-Object byte[] ($stream.Length - $from)
        $n = $stream.Read($bytes, 0, $bytes.Length)
        $text = [Text.Encoding]::ASCII.GetString($bytes, 0, $n)
        # Leave a half-written line for next time
        $end = $text.LastIndexOf("`n") + 1
        $s.At = $from + $end
        $all = [regex]::Matches($text.Substring(0, $end), '! Joining game|leaveUGCGameInternal|returnToLuaApp\b|Time to disconnect replication|SingleSurfaceApp\] destroy\b')
        if ($all.Count) { $s.In = $all[$all.Count - 1].Value -eq '! Joining game' }
    } catch { } finally { if ($stream) { $stream.Dispose() } }
    return $s.In
}

function Get-FrontId { [FrontWindow]::Id() }
function Get-FrontPath([int]$id) { [FrontWindow]::PathOf($id) }

# Programs like Roblox can stay behind without a window
function Test-Window($g) {
    try { $g.Process.Refresh(); return $g.Process.MainWindowHandle -ne [IntPtr]::Zero } catch { return $true }
}

# Notices when a game is really being played: it has to be the window in use for 5 seconds. After
# 30 seconds in another window, game mode waits in the background until the game is back in front.
function Watch-Game {
    if (-not $gameReady) { return }
    $now = Get-Date
    $gap = [math]::Min(10, ($now - $script:watched).TotalSeconds)
    $script:watched = $now
    $id = Get-FrontId
    if ($id -ne $script:frontWas) {
        $script:frontWas = $id
        $script:frontSince = $now
        $script:frontName = if ($id) { Get-GameName (Get-FrontPath $id) } else { '' }
    }
    $name = $script:frontName
    if ($name -eq 'Roblox' -and -not (Test-Roblox)) { $name = '' }
    if (-not $name) { $script:frontSince = $now }

    $g = $script:game
    if ($g) {
        $front = $name -and $id -eq $g.Id
        # BeamNG sends data the whole time you drive, also while you look at something else
        if ($g.Name -like 'BeamNG*' -and ($now - $script:driveSeen).TotalSeconds -lt 3) { $front = $true }
        if ($g.Name -eq 'Project Zomboid' -and ($now - $script:zomb.Seen).TotalSeconds -lt 3) { $front = $true }
        if ($front) { $g.Seen = $now; $g.Active = $true }
        $away = ($now - $g.Seen).TotalSeconds
        if ($g.Active -and $away -gt $(if ($g.Name -like 'BeamNG*' -or $g.Name -eq 'Project Zomboid') { 300 } else { 30 })) { $g.Active = $false; Write-Log "not playing $($g.Name) right now" }
        if ($g.Active) { $g.Played += $gap }
        $gone = $g.Process.HasExited -or -not (Get-Process -Id $g.Id)
        if (-not $gone -and $away -gt 10 -and -not (Test-Window $g)) { $gone = $true }
        # Moving from one Roblox game to another takes a moment
        if (-not $gone -and $g.Name -eq 'Roblox' -and $away -gt 20 -and -not (Test-Roblox)) { $gone = $true }
        $other = $name -and $id -ne $g.Id -and ($now - $script:frontSince).TotalSeconds -ge 5
        if (-not $gone -and -not $other) { return }
        Stop-Game
    }
    if (-not $name -or ($now - $script:frontSince).TotalSeconds -lt 5) { return }
    $script:game = @{
        Name = $name; Id = $id; Process = Get-Process -Id $id; Seen = $now; Active = $true; Played = ($now - $script:frontSince).TotalSeconds
        Count = 0; Cpu = 0; Gpu = 0; CpuTemp = $None; GpuTemp = $None; Watts = $None
    }
    Write-Log "playing $name"
}

# Adds a reading to the recap
function Add-GameReading($r) {
    $g = $script:game
    if (-not $g -or -not $g.Active) { return }
    $g.Count++
    $g.Cpu += [math]::Max(0, (Int $r.Cpu))
    $g.Gpu += [math]::Max(0, (Int $r.Gpu))
    foreach ($k in 'CpuTemp', 'GpuTemp', 'Watts') { $g[$k] = [math]::Max($g[$k], (Int $r[$k])) }
}

# The lines about games to send with the next reading
function Get-GameLines {
    if ($script:recap -and ($script:recap.Left -le 0 -or (Get-Date) -gt $script:recap.Until)) { $script:recap = $null }
    if ($script:recap) { $script:recap.Left--; $script:recap.Line; $script:recap.Trip }
    if ($script:game -and $script:game.Active) { 'M,{0},{1}' -f [int]$script:game.Played, $script:game.Name } else { 'M,-1,' }
}

# ---------- BeamNG ----------

$script:gauge = $null      # listens for the game's data
$script:gaugeBusy = $false
$script:driveSeen = [datetime]::MinValue
$script:modSeen = [datetime]::MinValue
$script:driveClock = [Diagnostics.Stopwatch]::StartNew()
$script:driveCount = 0

# ---------- what happened in BeamNG ----------

$script:trip = $null
$script:extra = ''         # the last lights, codes and car name, ready for the Flipper
$script:extraSent = ''
$script:extraWhen = [datetime]::MinValue
$script:dent = ''          # how damaged the car is, for the cracks in the screen
$script:dentSent = ''
$script:dentWhen = [datetime]::MinValue
$script:dentMark = ''
$script:dentLife = Get-Random -Maximum 9000
$script:blaze = @{ Id = ''; Booms = 0; Pops = 0; AllBooms = 0; AllPops = 0; Line = ''; Sent = ''; When = [datetime]::MinValue; Heard = [datetime]::MinValue }
$driveLog = Join-Path $PSScriptRoot 'BeamNG_drives.txt'
$recordFile = Join-Path $PSScriptRoot 'BeamNG_record.txt'

function New-Trip {
    $script:trip = @{
        Secs = 0.0; Meters = 0.0; Top = 0.0; TopCar = ''; Resets = 0; Crashes = 0; Jump = 0
        Cars = [ordered]@{}; Seen = @{}; Car = $null; Last = $null; Speed = 0.0; Damage = $null; CrashAt = [datetime]::MinValue
    }
}

# Adds one speed reading, in meters a second
function Add-Speed([double]$speed) {
    if (-not $script:trip) { New-Trip }
    $t = $script:trip
    $now = $script:driveClock.Elapsed.TotalSeconds
    $gap = if ($null -ne $t.Last) { $now - $t.Last } else { 0 }
    $t.Last = $now
    $was = $t.Speed
    $t.Speed = $speed
    if ($gap -le 0 -or $gap -gt 1.5) { return }
    foreach ($x in $t, $t.Car) {
        if (-not $x) { continue }
        if ($speed -gt 0.5) { $x.Secs += $gap; $x.Meters += ($speed + $was) / 2 * $gap }
        # One odd reading, like in the middle of a wheel spin on ice, still counts: it's what the dash said
        if ($speed -gt $x.Top) { $x.Top = $speed }
    }
}

# "PCSCANNER|2|id|car|lights|codes|damage|resets|metric|jump|redline" from the mod
function Read-Extra([string]$text) {
    $f = $text.Split('|')
    if ($f.Count -ne 11 -or $f[0] -ne 'PCSCANNER' -or $f[1] -ne '2') { return }
    foreach ($n in 4..10) { if ($f[$n] -notmatch '^\d{1,12}$') { return } }
    if (-not $script:trip) { New-Trip }
    $t = $script:trip
    $name = ($f[3] -replace '[^\x20-\x7E]', '' -replace '[*,]', ' ' -replace '\s+', ' ').Trim()
    if (-not $name) { $name = 'Car' }
    if ($name.Length -gt 23) { $name = $name.Substring(0, 23).Trim() }
    if (-not $t.Cars.Contains($name)) { $t.Cars[$name] = @{ Name = $name; Secs = 0.0; Meters = 0.0; Top = 0.0; Resets = 0 } }
    $t.Car = $t.Cars[$name]
    $id = $f[2]
    $damage = [long]$f[6]
    $resets = [int]$f[7]
    $seen = $t.Seen[$id]
    # A lower number means the car was loaded again, which starts the count over
    if ($seen -and $resets -gt $seen.Resets) {
        $t.Resets += $resets - $seen.Resets
        $t.Car.Resets += $resets - $seen.Resets
    }
    # A crash is a sudden jump in damage. Hits right after each other count as one.
    if ($seen -and $resets -eq $seen.Resets -and $t.LastId -eq $id -and $damage - $seen.Damage -gt 1500) {
        if (((Get-Date) - $t.CrashAt).TotalSeconds -gt 3) { $t.Crashes++ }
        $t.CrashAt = Get-Date
    }
    $t.LastId = $id
    $t.Seen[$id] = @{ Resets = $resets; Damage = $damage }
    $t.Jump = [math]::Max($t.Jump, [int]$f[9])
    # The second number changes with every reset and every other car, so the cracks know when to go away
    if ("$id/$resets" -ne $script:dentMark) { $script:dentMark = "$id/$resets"; $script:dentLife++ }
    $script:dent = 'w,{0},{1}' -f [math]::Min($damage, 9999999), $script:dentLife
    $script:extra = 'I,{0},{1},{2},{3},{4}' -f $f[4], $f[5], $f[8], $f[10], $name
}

# The lights and codes, if they changed or it's been a while
function Get-ExtraLine {
    if (-not $script:extra) { return $null }
    if ($script:extra -eq $script:extraSent -and ((Get-Date) - $script:extraWhen).TotalSeconds -lt 5) { return $null }
    $script:extraSent = $script:extra
    $script:extraWhen = Get-Date
    return $script:extra
}

# Fire, water, explosions, broken engines, smoke and leaks. Every car counts for itself, so only what's new is added up.
function Read-Blaze([string]$id, [int[]]$v) {
    $b = $script:blaze
    if ($b.Id -eq $id) {
        if ($v[2] -gt $b.Booms) { $b.AllBooms++ }
        if ($v[3] -gt $b.Pops) { $b.AllPops++ }
    }
    $b.Id = $id; $b.Booms = $v[2]; $b.Pops = $v[3]
    $b.Line = 'f,{0},{1},{2},{3},{4},{5}' -f [math]::Min($v[0], 100), [math]::Min($v[1], 100), $b.AllBooms, $b.AllPops, [math]::Min($v[4], 100), $v[5]
    $b.Heard = Get-Date
}

# Right away if something changed, or else once a second
function Get-BlazeLine {
    $b = $script:blaze
    $now = Get-Date
    if (-not $b.Line -or ($now - $b.Heard).TotalSeconds -gt 3) { return $null }
    if ($b.Line -eq $b.Sent -and ($now - $b.When).TotalSeconds -lt 1) { return $null }
    $b.Sent = $b.Line
    $b.When = $now
    return $b.Line
}

# How damaged the car is, if that changed or it's been a while
function Get-DentLine {
    if (-not $script:dent) { return $null }
    if ($script:dent -eq $script:dentSent -and ((Get-Date) - $script:dentWhen).TotalSeconds -lt 5) { return $null }
    $script:dentSent = $script:dent
    $script:dentWhen = Get-Date
    return $script:dent
}

# The lines for the Flipper's recap. Also writes the drive down.
function Get-TripLines($t, [int]$number) {
    $record = 0.0
    try { $record = [double]::Parse([IO.File]::ReadAllText($recordFile), [Globalization.CultureInfo]::InvariantCulture) } catch { }
    $new = [int]($t.Top -gt $record)
    if ($new) { [IO.File]::WriteAllText($recordFile, $t.Top.ToString([Globalization.CultureInfo]::InvariantCulture)) }
    $cars = @($t.Cars.Values | Where-Object { $_.Secs -ge 1 } | Sort-Object { -$_.Secs })
    'T,' + ((@($number, [int]$t.Secs, [int]$t.Meters, [int]($t.Top * 100), $t.Resets, $t.Crashes, $t.Jump, $cars.Count, $new)) -join ',')
    for ($i = 0; $i -lt [math]::Min(6, $cars.Count); $i++) {
        $c = $cars[$i]
        'K,' + ((@($number, $i, [int]$c.Secs, [int]$c.Meters, [int]($c.Top * 100), $c.Resets, $c.Name)) -join ',')
    }
    $mph = { param($s) [int]($s * 2.23694) }
    $miles = { param($m) '{0:N1}' -f ($m / 1609.344) }
    $text = @("$(Get-Date -Format 'yyyy-MM-dd HH:mm')  top $(& $mph $t.Top) mph$(if ($new) { ' (new record)' }), $(& $miles $t.Meters) miles, $([int]($t.Secs / 60)) min driving, $($t.Resets) resets, $($t.Crashes) crashes, best jump $('{0:N1}' -f ($t.Jump / 1000)) s")
    $text += foreach ($c in $cars) { "    $($c.Name): top $(& $mph $c.Top) mph, $(& $miles $c.Meters) miles, $($c.Resets) resets" }
    Add-Content -Path $driveLog -Value $text
}

function Test-BeamNG { $script:game -and $script:game.Name -like 'BeamNG*' }

# Windows hands copies of open connections to every program this one starts. So the port could stay
# taken by a leftover nvidia-smi after this program was closed. This keeps the copy from being made.
try {
    Add-Type -Namespace PCScanner -Name Handles -ErrorAction Stop -MemberDefinition '[DllImport("kernel32.dll", SetLastError = true)] public static extern bool SetHandleInformation(IntPtr handle, uint mask, uint flags);'
} catch { }

function Open-Gauge {
    $g = New-Object Net.Sockets.UdpClient (New-Object Net.IPEndPoint ([Net.IPAddress]::Loopback), 4444)
    try { [void][PCScanner.Handles]::SetHandleInformation($g.Client.Handle, 1, 0) } catch { }
    return $g
}

# Stops an nvidia-smi that an earlier PC Scanner left behind. Only ones started with this program's own
# exact question, and only if whatever started them is gone.
function Clear-Leftovers {
    $count = 0
    foreach ($p in @(Get-CimInstance Win32_Process -Filter "Name='nvidia-smi.exe'")) {
        if ("$($p.CommandLine)" -notlike '*--query-gpu=utilization.gpu,temperature.gpu,power.draw,memory.used,memory.total,fan.speed *--loop=1*') { continue }
        if ($p.ParentProcessId -eq $PID) { continue }
        $parent = Get-CimInstance Win32_Process -Filter "ProcessId=$($p.ParentProcessId)"
        if ($parent -and $parent.CreationDate -le $p.CreationDate) { continue }
        Stop-Process -Id $p.ProcessId -Force
        $count++
    }
    if ($count) { Write-Log "stopped $count leftover nvidia-smi" }
    return $count
}

# For the log, so it's clear what to close
function Get-PortOwner {
    $owner = @(Get-NetUDPEndpoint -LocalPort 4444)[0].OwningProcess
    if (-not $owner) { return 'unknown' }
    $name = (Get-Process -Id $owner).ProcessName
    if ($name) { return "$name ($owner)" }
    return "a program that was closed ($owner)"
}

$script:gaugeRetry = [DateTime]::MinValue

function Update-Gauge {
    if (Test-BeamNG) {
        if ($script:gauge) { return }
        try {
            try { $script:gauge = Open-Gauge } catch {
                # Taken. If that's because of a leftover, clear it and try once more
                if ((Get-Date) -lt $script:gaugeRetry) { throw }
                $script:gaugeRetry = (Get-Date).AddSeconds(20)
                if (-not (Clear-Leftovers)) { throw }
                Pause-For 300
                $script:gauge = Open-Gauge
            }
            if ($script:gaugeBusy -or -not $script:driveCount) { Write-Log 'listening for BeamNG' }
            $script:gaugeBusy = $false
            (Get-Process -Id $PID).PriorityClass = 'Normal'   # keep up with the game
        } catch {
            if (-not $script:gaugeBusy) { Write-Log "can't listen for BeamNG: $_ | port 4444 belongs to $(Get-PortOwner)" }
            $script:gaugeBusy = $true
        }
    } else {
        if ($script:gauge) {
            $script:gauge.Close()
            $script:gauge = $null
            $script:extra = $script:extraSent = $script:nav = $script:navSent = $script:brakes = $script:brakesSent = ''
            $script:route = $null
            $script:routeQueue.Clear()
            (Get-Process -Id $PID).PriorityClass = 'BelowNormal'
        }
        $script:gaugeBusy = $false
        Stop-Worker
    }
}

# Turns one OutGauge message into a line for the Flipper, or nothing if it's something else
function Get-DriveLine([byte[]]$b, [long]$ms) {
    if ($b.Length -ne 92 -and $b.Length -ne 96) { return $null }
    $f = { param($at) $x = [BitConverter]::ToSingle($b, $at); if ([single]::IsNaN($x) -or [single]::IsInfinity($x)) { 0 } else { [math]::Max(-99999, [math]::Min(99999, $x)) } }
    $n = @(
        ($ms % 100000000), [BitConverter]::ToUInt16($b, 8), $b[10],
        [int]([math]::Abs((& $f 12)) * 100), [int](& $f 16), [int]((& $f 20) * 100), [int](& $f 24), [int]((& $f 28) * 100),
        [int](& $f 36), ([BitConverter]::ToUInt32($b, 44) -band 0xFFFF),
        [int]((& $f 48) * 100), [int]((& $f 52) * 100), [int]((& $f 56) * 100)
    )
    return 'D,' + ($n -join ',')
}

# The g-forces go along ten times a second, and a crash right away
$script:force = ''
$script:hit = 0
$script:bump = 0
$script:forceClock = [Diagnostics.Stopwatch]::StartNew()

function Get-ForceLine {
    if (-not $script:force -or (-not $script:hit -and $script:forceClock.ElapsedMilliseconds -lt 95)) { return $null }
    $line = "P,$($script:force),$($script:hit)"
    $script:force = ''
    $script:hit = $script:bump = 0
    $script:forceClock.Restart()
    return $line
}

# The mini map. The mod sends the roads around the car in up to 12 pieces, which are only passed on while
# the map is open on the Flipper. It says so itself: "map0" is open without roads, "map1" with.
$script:place = ''          # where the car is
$script:mapWant = -1        # what the Flipper said, or -1 if the map isn't open
$script:roads = $null       # the newest pieces from the mod
$script:roadQueue = New-Object Collections.Queue
$script:roadsSent = ''
$script:roadsWhen = [datetime]::MinValue
$script:roadTurn = $false

function Read-Road([string]$said) {
    if ($said -notmatch '^PCSCANROAD\|((\d{1,2})\|(\d{1,2})\|(\d{1,2})\|(-?\d{1,6}\|-?\d{1,6}))\|([0-o]{0,144})$') { return }
    $id = "$($Matches[2]) $($Matches[4]) $($Matches[5])"
    if (-not $script:roads -or $script:roads.Id -ne $id) { $script:roads = @{ Id = $id; Count = [int]$Matches[4]; Lines = @{} } }
    $script:roads.Lines[[int]$Matches[3]] = 'Y,' + $Matches[1].Replace('|', ',') + ',' + $Matches[6]
}

# The shape of the land for the color map: 22 pieces, only for a Cardputer. It says "land0" while it has none.
$script:land = $null
$script:landQueue = New-Object Collections.Queue
$script:landSent = ''
$script:landWant = $false
$script:landWhen = [datetime]::MinValue

function Read-Land([string]$said) {
    if ($said -notmatch '^PCSCANLAND\|((\d{1,2})\|(\d{1,2})\|(\d{1,2})\|(-?\d{1,6}\|-?\d{1,6})\|-?\d{1,6}\|\d{1,5}\|\d)\|([0-o]{65,130})$') { return }
    $id = "$($Matches[2]) $($Matches[4]) $($Matches[5])"
    if (-not $script:land -or $script:land.Id -ne $id) { $script:land = @{ Id = $id; Count = [int]$Matches[4]; Lines = @{} } }
    $script:land.Lines[[int]$Matches[3]] = 'l,' + $Matches[1].Replace('|', ',') + ',' + $Matches[6]
}

# The speed limit in cm a second, or 0 if there is none. Sent when it changes and now and then.
$script:limit = -1
$script:limitSent = -1
$script:limitWhen = [datetime]::MinValue

function Get-LimitLine {
    if ($script:limit -lt 0 -or ($script:limit -eq $script:limitSent -and ((Get-Date) - $script:limitWhen).TotalSeconds -lt 4)) { return $null }
    $script:limitSent = $script:limit
    $script:limitWhen = Get-Date
    return "J,$($script:limit)"
}

# The route on the game's map. The next turn goes along five times a second, and right away when something
# changes. The Flipper counts down in between. The line on the map goes ahead of the roads.
$script:nav = ''
$script:navSent = ''
$script:navClock = [Diagnostics.Stopwatch]::StartNew()
$script:route = $null
$script:routeQueue = New-Object Collections.Queue

function Get-NavLine {
    if (-not $script:nav) { return $null }
    $key = ($script:nav.Split(',')[1, 2, 3, 5]) -join ','
    if ($key -eq $script:navSent -and $script:navClock.ElapsedMilliseconds -lt $(if ($key -like '*,0,0,0') { 1500 } else { 190 })) { return $null }
    $line = $script:nav
    $script:nav = ''
    $script:navSent = $key
    $script:navClock.Restart()
    return $line
}

function Read-Route([string]$said) {
    if ($said -notmatch '^PCSCANROUTE\|((\d{1,2})\|([1-3])\|([1-3])\|(-?\d{1,6}\|-?\d{1,6}))\|([0-o]{4,144})$') { return }
    $id = "$($Matches[2]) $($Matches[4]) $($Matches[5])"
    # The mod says it all again every 5 seconds, in case the Flipper missed some
    if (-not $script:route -or $script:route.Id -ne $id -or $Matches[3] -eq '1') { $script:route = @{ Id = $id; Count = [int]$Matches[4]; Lines = @{} } }
    $script:route.Lines[[int]$Matches[3]] = 'r,' + $Matches[1].Replace('|', ',') + ',' + $Matches[6]
    if ($script:route.Lines.Count -eq $script:route.Count) { $script:routeQueue.Clear(); foreach ($n in 1..$script:route.Count) { $script:routeQueue.Enqueue($script:route.Lines[$n]) } }
}

# Brake temperatures: five times a second while that screen is open, and otherwise once a second for the warning
$script:brakes = ''
$script:brakesSent = ''
$script:brakeWant = $false
$script:brakeClock = [Diagnostics.Stopwatch]::StartNew()

function Get-BrakeLine {
    if (-not $script:brakes) { return $null }
    $wait = if ($script:brakes -eq $script:brakesSent) { 2000 } elseif ($script:brakeWant) { 190 } else { 1000 }
    if ($script:brakeClock.ElapsedMilliseconds -lt $wait) { return $null }
    $script:brakesSent = $script:brakes
    $script:brakes = ''
    $script:brakeClock.Restart()
    return $script:brakesSent
}

# How the engine is doing, ten times a second, but only while the gauges are open
$script:engine = ''
$script:engineWant = $false
$script:engineClock = [Diagnostics.Stopwatch]::StartNew()

function Get-EngineLine {
    if (-not $script:engine -or -not $script:engineWant -or $script:engineClock.ElapsedMilliseconds -lt 95) { return $null }
    $line = $script:engine
    $script:engine = ''
    $script:engineClock.Restart()
    return $line
}

# The next line for the map, if it's open
function Get-MapLine {
    if ($script:mapWant -lt 0) { return $null }
    $r = $script:roads
    if ($r -and $r.Lines.Count -eq $r.Count) {
        # New roads, or the Flipper still has none
        $lost = $script:mapWant -eq 0 -and -not $script:roadQueue.Count -and ((Get-Date) - $script:roadsWhen).TotalSeconds -gt 4
        if ($script:roadsSent -ne $r.Id -or $lost) {
            $script:roadQueue.Clear()
            foreach ($n in 1..$r.Count) { $script:roadQueue.Enqueue($r.Lines[$n]) }
            $script:roadsSent = $r.Id
            $script:roadsWhen = Get-Date
        }
    }
    $r = $script:land
    if ($r -and $r.Lines.Count -eq $r.Count -and (Get-Kind) -eq 'Cardputer') {
        $lost = $script:landWant -and -not $script:landQueue.Count -and ((Get-Date) - $script:landWhen).TotalSeconds -gt 4
        if ($script:landSent -ne $r.Id -or $lost) {
            $script:landQueue.Clear()
            foreach ($n in 1..$r.Count) { $script:landQueue.Enqueue($r.Lines[$n]) }
            $script:landSent = $r.Id
            $script:landWhen = Get-Date
        }
    }
    # They take turns, so the car keeps moving while roads are coming in
    $script:roadTurn = -not $script:roadTurn
    if ($script:roadTurn -and $script:routeQueue.Count) { return $script:routeQueue.Dequeue() }
    if ($script:roadTurn -and $script:roadQueue.Count) { $script:roadsWhen = Get-Date; return $script:roadQueue.Dequeue() }
    if ($script:roadTurn -and $script:landQueue.Count) { $script:landWhen = Get-Date; return $script:landQueue.Dequeue() }
    $line = $script:place
    $script:place = ''
    return $line
}

# ---------- Project Zomboid ----------

# The mod writes how your character is doing in a small file, four times a second. This reads it and sends what
# changed. The streets on the map come from the game's own map file, and only the ones you've found already.
$zombFile = Join-Path $env:USERPROFILE 'Zomboid\mod_storage\pcscanner\live.txt'
$zombList = Join-Path $PSScriptRoot 'Zomboid checklist.txt'
$script:zomb = @{ Open = $false; Number = ''; Seen = [datetime]::MinValue; Data = @{}; Flags = @('0', '0'); Sent = @{}; When = @{}; Until = [datetime]::MinValue }
$script:zombMap = $null     # the streets, once they're loaded
$script:zombListWas = ''
$script:zombItems = @()
$script:zombListId = 1

function Test-Zomboid { $script:game -and $script:game.Name -eq 'Project Zomboid' }

# Takes what's in the file apart. It's written while this reads it, so half a file is ignored.
function Read-ZombText([string]$text) {
    if ($text -notmatch '^PCSCANPZ\|1\|(\d+)\|[^|\r\n]*\|([01])\|([01])\|([01])\r?\n') { return $false }
    $number = $Matches[1]; $flags = $Matches[3], $Matches[4]
    if ($text -notmatch "\nEND\|$number\r?\n$" -or $number -eq $script:zomb.Number) { return $false }
    $data = @{ NOTE = @(); SKILL = @(); DAY = @() }
    foreach ($line in $text.Split("`n")) {
        $at = $line.IndexOf('|')
        if ($at -lt 1) { continue }
        $kind = $line.Substring(0, $at); $rest = $line.Substring($at + 1).TrimEnd("`r")
        if ($kind -in 'NOTE', 'SKILL', 'DAY') { $data[$kind] += $rest } else { $data[$kind] = $rest }
    }
    $script:zomb.Number = $number; $script:zomb.Flags = $flags; $script:zomb.Data = $data; $script:zomb.Seen = Get-Date
    return $true
}

function Read-ZombFile {
    $stream = $null
    try {
        $stream = New-Object IO.FileStream $zombFile, 'Open', 'Read', 'ReadWrite, Delete'
        if ($stream.Length -gt 60000) { return }
        $bytes = New-Object byte[] $stream.Length
        $n = $stream.Read($bytes, 0, $bytes.Length)
        if (Read-ZombText ([Text.Encoding]::UTF8.GetString($bytes, 0, $n))) { Add-ZombTrip }
    } catch { } finally { if ($stream) { $stream.Dispose() } }
}

# Only letters that the small screens have, and nothing that means something in a message
function Get-Plain([string]$text, [int]$most) {
    $t = -join ($text.Normalize('FormD').ToCharArray() | Where-Object { [Globalization.CharUnicodeInfo]::GetUnicodeCategory($_) -ne 'NonSpacingMark' })
    $t = ($t -replace '[^\x20-\x7E]', '' -replace '[*]', '' -replace '\s+', ' ').Trim()
    return $t.Substring(0, [math]::Min($most, $t.Length))
}

# ---------- its map ----------

# Reads the streets and town names from the game's folder. Every street is a list of straight pieces, and each piece is
# in the squares of 256 by 256 that it goes through, so that the ones nearby are found quickly.
function Import-ZombMap([string]$folder) {
    $map = @{ Pieces = New-Object 'System.Collections.Generic.List[object]'; Near = @{}; Towns = @(); X = [int]::MaxValue; Y = 0; Known = ''; Id = 0; Local = @() }
    $xml = New-Object Xml.XmlDocument
    $xml.Load((Join-Path $folder 'streets.xml'))
    foreach ($street in $xml.DocumentElement.ChildNodes) {
        if ($street.LocalName -ne 'street') { continue }
        $name = Get-Plain $street.GetAttribute('name') 20
        $width = [double]::Parse($street.GetAttribute('width'), [Globalization.CultureInfo]::InvariantCulture)
        $last = $null
        foreach ($point in $street.GetElementsByTagName('point')) {
            $p = [double]::Parse($point.GetAttribute('x'), [Globalization.CultureInfo]::InvariantCulture), [double]::Parse($point.GetAttribute('y'), [Globalization.CultureInfo]::InvariantCulture)
            if ($last) {
                $n = $map.Pieces.Count
                $map.Pieces.Add(@($last[0], $last[1], $p[0], $p[1], $width, $name))
                for ($cx = [math]::Floor([math]::Min($last[0], $p[0]) / 256); $cx -le [math]::Floor([math]::Max($last[0], $p[0]) / 256); $cx++) {
                    for ($cy = [math]::Floor([math]::Min($last[1], $p[1]) / 256); $cy -le [math]::Floor([math]::Max($last[1], $p[1]) / 256); $cy++) {
                        $key = "$cx,$cy"
                        if (-not $map.Near.ContainsKey($key)) { $map.Near[$key] = New-Object 'System.Collections.Generic.List[int]' }
                        $map.Near[$key].Add($n)
                    }
                }
            }
            $last = $p
        }
    }
    $signs = Join-Path $folder 'worldmap-annotations.lua'
    if (Test-Path -LiteralPath $signs) {
        $map.Towns = @(foreach ($m in [regex]::Matches([IO.File]::ReadAllText($signs), '"MapLabel_(\w+)", "text-town", (\d+), (\d+)')) {
            , @(($m.Groups[1].Value -creplace '(?<=[a-z])(?=[A-Z])', ' '), [int]$m.Groups[2].Value, [int]$m.Groups[3].Value)
        })
    }
    return $map
}

# Whether you've been near this spot. The mod sends 32 by 32 blocks of 32 squares, four in each letter.
function Test-Found($known, [double]$x, [double]$y) {
    $i = [int][math]::Floor(($x - $known.X) / 32); $j = [int][math]::Floor(($y - $known.Y) / 32)
    if ($i -lt 0 -or $j -lt 0 -or $i -gt 31 -or $j -gt 31) { return $false }
    return ([Convert]::ToInt32($known.Bits.Substring($j * 8 + ($i -shr 2), 1), 16) -band (8 -shr ($i -band 3))) -ne 0
}

function Get-Pair([double]$v) { $n = [int][math]::Max(0, [math]::Min(4095, [math]::Round($v))); return [string][char](48 + ($n -shr 6)) + [char](48 + ($n -band 63)) }

# The found pieces of street within 500 meters, as lines for the map. North is up there, so y is the other way around.
function Update-ZombMap([int]$x, [int]$y, [string]$found) {
    $map = $script:zombMap
    if (-not $map -or $found -notmatch '^(-?\d+)\|(-?\d+)\|([0-9a-f]{256})$') { return }
    if ([math]::Abs($x - $map.X) -lt 100 -and [math]::Abs($y - $map.Y) -lt 100 -and $found -eq $map.Known) { return }
    $known = @{ X = [int]$Matches[1]; Y = [int]$Matches[2]; Bits = $Matches[3] }
    $map.X = $x; $map.Y = $y; $map.Known = $found
    $seen = @{}; $list = New-Object 'System.Collections.Generic.List[object]'
    foreach ($cx in ([math]::Floor(($x - 500) / 256))..([math]::Floor(($x + 500) / 256))) {
        foreach ($cy in ([math]::Floor(($y - 500) / 256))..([math]::Floor(($y + 500) / 256))) {
            foreach ($n in $map.Near["$cx,$cy"]) {
                if ($null -eq $n -or $seen[$n]) { continue }
                $seen[$n] = $true
                $p = $map.Pieces[$n]
                $dx = $p[2] - $p[0]; $dy = $p[3] - $p[1]
                $steps = [int][math]::Max(1, [math]::Ceiling([math]::Sqrt($dx * $dx + $dy * $dy) / 16))
                $from = -1
                for ($i = 0; $i -le $steps; $i++) { # longer stretches that are all found go in one piece
                    $on = $false
                    if ($i -lt $steps) {
                        $mx = $p[0] + $dx * ($i + 0.5) / $steps; $my = $p[1] + $dy * ($i + 0.5) / $steps
                        $on = [math]::Abs($mx - $x) -lt 500 -and [math]::Abs($my - $y) -lt 500 -and (Test-Found $known $mx $my)
                    }
                    if ($on -and $from -lt 0) { $from = $i }
                    if (-not $on -and $from -ge 0) {
                        $a = $p[0] + $dx * $from / $steps; $b = $p[1] + $dy * $from / $steps; $c = $p[0] + $dx * $i / $steps; $d = $p[1] + $dy * $i / $steps
                        $far = [math]::Min([math]::Abs($a - $x) + [math]::Abs($b - $y), [math]::Abs($c - $x) + [math]::Abs($d - $y))
                        $list.Add([pscustomobject]@{ Far = $far; At = @($a, $b, $c, $d); Width = $p[4]; Name = $p[5] })
                        $from = -1
                    }
                }
            }
        }
    }
    $map.Local = @($list | Sort-Object Far | Select-Object -First 192)
    $all = foreach ($r in $map.Local) {
        (Get-Pair (($r.At[0] - $x + 512) * 4)) + (Get-Pair (($y - $r.At[1] + 512) * 4)) + (Get-Pair (($r.At[2] - $x + 512) * 4)) + (Get-Pair (($y - $r.At[3] + 512) * 4)) + [char](48 + [int][math]::Min(63, $r.Width))
    }
    $all = @($all)
    $parts = [int][math]::Max(1, [math]::Ceiling($all.Count / 16))
    $map.Id = $map.Id % 99 + 1
    $lines = @{}
    foreach ($n in 1..$parts) { $lines[$n] = "Y,$($map.Id),$n,$parts,$x,$(-$y)," + (-join @($all | Select-Object -Skip (($n - 1) * 16) -First 16)) }
    $script:roads = @{ Id = "zomboid $($map.Id)"; Count = $parts; Lines = $lines }
}

# The street you're on and the town you're in, if there is one
function Get-ZombPlace([int]$x, [int]$y) {
    $map = $script:zombMap
    if (-not $map) { return '' }
    $best = 30.0; $street = ''
    foreach ($r in $map.Local) {
        if ($r.Far -gt 1200) { break }
        $dx = $r.At[2] - $r.At[0]; $dy = $r.At[3] - $r.At[1]; $len = $dx * $dx + $dy * $dy
        $t = if ($len -gt 0) { [math]::Max(0.0, [math]::Min(1.0, (($x - $r.At[0]) * $dx + ($y - $r.At[1]) * $dy) / $len)) } else { 0 }
        $ex = $r.At[0] + $t * $dx - $x; $ey = $r.At[1] + $t * $dy - $y; $off = [math]::Sqrt($ex * $ex + $ey * $ey)
        if ($off -lt $best) { $best = $off; $street = $r.Name }
    }
    $town = ''; $near = 1100.0
    foreach ($t in $map.Towns) { $off = [math]::Sqrt([math]::Pow($t[1] - $x, 2) + [math]::Pow($t[2] - $y, 2)); if ($off -lt $near * $(if ($t[0] -eq 'Louisville') { 2 } else { 1 })) { $near = $off; $town = $t[0] } }
    return (@($street, $town) | Where-Object { $_ }) -join ', '
}

# ---------- the checklist ----------

# A text file with one thing on each line: "[ ] Find a generator", or "[x]" once it's done
function Read-ZombList {
    if (-not (Test-Path -LiteralPath $zombList)) {
        [IO.File]::WriteAllText($zombList, "[ ] Find a safe house`r`n[ ] Fill up on water`r`n[ ] Find a backpack`r`n[ ] Get tools`r`n[ ] Find a generator`r`n")
    }
    $text = [IO.File]::ReadAllText($zombList)
    if ($text -eq $script:zombListWas) { return }
    $script:zombListWas = $text
    $script:zombListId = $script:zombListId % 98 + 1
    $script:zombItems = @(foreach ($line in ($text -split '\r?\n')) {
        if ($line -match '^\s*(?:\[([ xX]?)\])?\s*(\S.*)$') { $name = Get-Plain $Matches[2] 23; if ($name) { @{ Done = "$($Matches[1])" -eq 'x'; Name = $name } } }
    }) | Select-Object -First 10
    $script:zombItems = @($script:zombItems)
}

# Something was ticked on the Flipper or Cardputer: " ck4.1f" is list 4 with one bit for each thing
function Save-ZombTicks([int]$id, [int]$ticks) {
    if ($id -ne $script:zombListId -or -not $script:zombItems.Count) { return }
    $n = 0
    $lines = foreach ($line in ([IO.File]::ReadAllText($zombList) -split '\r?\n')) {
        if ($n -lt 10 -and $line -match '^(\s*)(?:\[[ xX]?\])?\s*(\S.*)$' -and (Get-Plain $Matches[2] 23)) { "$($Matches[1])[$(if ($ticks -shr $n -band 1) { 'x' } else { ' ' })] $($Matches[2])"; $n++ } else { $line }
    }
    [IO.File]::WriteAllText($zombList, ($lines -join "`r`n"))
}

# ---------- what happened in the game ----------

# Adds up everything for the recap, from one look at the file to the next
$zombLog = Join-Path $PSScriptRoot 'Zomboid_games.txt'
$zombRecord = Join-Path $PSScriptRoot 'Zomboid_record.txt'
$script:zombTrip = $null

function New-ZombTrip {
    $script:zombTrip = @{ Looks = 0; Kills = 0; Hours = 0; Damage = 0; Lowest = 100; Wounds = 0; Bandages = 0; Panics = 0; Deaths = 0; Walked = 0.0; Drove = 0.0
        Pages = 0; Meals = 0; Crafted = 0; Slept = 0; Levels = 0; Ups = [ordered]@{}; Skills = @{}; Was = $null; Dead = $false }
}

function Add-ZombTrip {
    if (-not $script:zombTrip) { New-ZombTrip }
    $t = $script:zombTrip; $d = $script:zomb.Data
    if ($script:zomb.Flags[1] -eq '1') { # the next character starts from nothing
        if (-not $t.Dead) { $t.Deaths++; $t.Dead = $true; $t.Was = $null; $t.Skills = @{} }
        return
    }
    $t.Dead = $false
    if (-not $d.STAT -or -not $d.LIFE -or -not $d.DO -or -not $d.POS) { return }
    $life = [int[]]$d.LIFE.Split('|'); $pos = [int[]]$d.POS.Split('|'); $do = $d.DO.Split('|')
    $n = @{ Hours = $life[0]; Kills = $life[1]; Clock = $life[2] * 60 + $life[3]; Health = [int]$d.STAT.Split('|')[0]; X = $pos[0]; Y = $pos[1]
        Kind = [int]$do[0]; Done = [int]$do[1]; Page = [int]$do[3]; What = "$($do[5])"
        Hurt = @(if ($d.BODY) { foreach ($part in $d.BODY.Split('|')) { [int]$part.Split(',')[1] } }); Panic = if ("$($d.MOOD)".Length -gt 3) { [int]"$($d.MOOD[3])" } else { 0 } }
    $w = $t.Was
    # Another save was loaded
    if ($w -and ($n.Hours -lt $w.Hours -or $n.Hours -gt $w.Hours + 3)) { $w = $null; $t.Skills = @{} }
    $t.Was = $n; $t.Looks++; $t.Hours = $n.Hours
    if ($n.Health -ge 0) { $t.Lowest = [math]::Min($t.Lowest, $n.Health) }
    foreach ($s in $d.SKILL) {
        $f = $s.Split('|'); $level = [int]$f[0]; $name = $f[2]
        if ($t.Skills.ContainsKey($name) -and $level -gt $t.Skills[$name]) {
            $from = if ($t.Ups.Contains($name) -and $t.Ups[$name][1] -eq $t.Skills[$name]) { $t.Ups[$name][0] } else { $t.Skills[$name] }
            $t.Ups[$name] = @($from, $level); $t.Levels += $level - $t.Skills[$name]
        }
        $t.Skills[$name] = $level
    }
    if (-not $w) { return }
    $t.Kills += [math]::Max(0, $n.Kills - $w.Kills)
    if ($n.Health -ge 0 -and $w.Health -gt $n.Health) { $t.Damage += $w.Health - $n.Health }
    if ($n.Hurt.Count -eq $w.Hurt.Count) {
        for ($i = 0; $i -lt $n.Hurt.Count; $i++) {
            $new = $n.Hurt[$i]; $old = $w.Hurt[$i]
            if ($new -band (-bnot $old) -band 0x187E) { $t.Wounds++ }
            if ($new -band 256 -and (-not ($old -band 256) -or ($old -band 512 -and -not ($new -band 512)))) { $t.Bandages++ }
        }
    }
    if ($n.Panic -ge 3 -and $w.Panic -lt 3) { $t.Panics++ }
    $far = [math]::Sqrt([math]::Pow($n.X - $w.X, 2) + [math]::Pow($n.Y - $w.Y, 2))
    if ($far -lt 60) { if ($n.What -in 'Driving', 'In a vehicle') { $t.Drove += $far } else { $t.Walked += $far } }
    $again = $n.Kind -ne $w.Kind -or $n.What -ne $w.What -or $n.Done -lt $w.Done
    if ($again -and $n.Kind -eq 3) { $t.Meals++ }
    if ($again -and $n.Kind -eq 4) { $t.Crafted++ }
    if ($n.Kind -eq 2 -and $w.Kind -eq 2 -and $n.What -eq $w.What -and $n.Page -gt $w.Page) { $t.Pages += $n.Page - $w.Page }
    if ($n.Kind -eq 7 -and $w.Kind -eq 7) { $slept = ($n.Clock - $w.Clock + 1440) % 1440; if ($slept -lt 240) { $t.Slept += $slept } }
}

# The lines for the recap. Also writes the game down.
function Get-ZombTripLines($t, [int]$number) {
    $record = 0
    try { $record = [int][IO.File]::ReadAllText($zombRecord) } catch { }
    $new = [int]($t.Kills -gt $record)
    if ($new) { [IO.File]::WriteAllText($zombRecord, "$($t.Kills)") }
    'z,g,' + ((@($number, $t.Kills, $new, $t.Hours, $t.Damage, $t.Lowest, $t.Wounds, $t.Bandages, $t.Panics, $t.Deaths, [int]$t.Walked, [int]$t.Drove, $t.Pages, $t.Meals, $t.Crafted, $t.Slept, $t.Levels)) -join ',')
    $i = 0
    foreach ($name in @($t.Ups.Keys | Sort-Object { $t.Ups[$_][0] - $t.Ups[$_][1] } | Select-Object -First 4)) { "z,u,$number,$i,$($t.Ups[$name][0]),$($t.Ups[$name][1]),$(Get-Plain $name 15)"; $i++ }
    $miles = { param($m) '{0:N1}' -f ($m / 1609.344) }
    Add-Content -Path $zombLog -Value "$(Get-Date -Format 'yyyy-MM-dd HH:mm')  $($t.Kills) zombies killed$(if ($new) { ' (new record)' }), alive for $([math]::Floor($t.Hours / 24)) days $($t.Hours % 24) h, $($t.Damage)% damage, lowest health $($t.Lowest)%, $($t.Wounds) wounds, $($t.Bandages) bandages, $($t.Panics) panics, $($t.Deaths) deaths, walked $(& $miles $t.Walked) miles, drove $(& $miles $t.Drove) miles, $($t.Pages) pages, $($t.Meals) meals, $($t.Crafted) crafted, slept $([int]($t.Slept / 60)) h, $($t.Levels) level ups"
}

# ---------- what goes to the Flipper ----------

# Everything there is to say right now, by name. The number is how often it's repeated in seconds, in case it got lost.
function Get-ZombNews {
    $z = $script:zomb; $d = $z.Data
    $live = ((Get-Date) - $z.Seen).TotalSeconds -lt 6
    $news = [ordered]@{}
    $news.q = @("z,q,$(if (-not $live) { 1 } elseif ($z.Flags[1] -eq '1') { 4 } elseif ($z.Flags[0] -eq '1') { 3 } else { 2 })", 3)
    if (-not $live) { return $news }
    if ($d.STAT) { $news.s = @("z,s,$($d.STAT.Replace('|', ','))", 5) }
    if ($d.DO) {
        $f = $d.DO.Split('|')
        if ($f.Count -ge 6) { $news.a = @("z,a,$($f[0..4] -join ','),$(Get-Plain ($f[5..($f.Count - 1)] -join ' ') 31)", 5) }
    }
    if ($d.POS) {
        $f = [int[]]$d.POS.Split('|'); $car = if ($d.CAR) { [int[]]$d.CAR.Split('|') } else { $null }
        $news.p = @("z,p,$($f[0]),$(-$f[1]),$($f[3]),$($f[2]),$(if ($car) { "1,$($car[0]),$(-$car[1])" } else { '0,0,0' })", 4)
        if ($d.KNOWN) { Update-ZombMap $f[0] $f[1] $d.KNOWN }
        $news.n = @("z,n,$(Get-Plain (Get-ZombPlace $f[0] $f[1]) 29)", 6)
    }
    if ($d.BODY) {
        $parts = foreach ($part in $d.BODY.Split('|')) { $v = [int[]]$part.Split(','); '{0:x2}{1:x4}{2:x2}' -f [math]::Max(0, [math]::Min(255, $v[0])), ($v[1] -band 0xFFFF), [math]::Max(0, [math]::Min(255, $v[2])) }
        if (@($parts).Count -eq 17) { $news.b = @("z,b,$(-join $parts)", 6) }
    }
    if ($d.MOOD) { $news.m = @("z,m,$($d.MOOD)", 6) }
    if ($d.LIFE) { $f = [int[]]$d.LIFE.Split('|'); $news.l = @("z,l,$($f[0]),$($f[1]),$($f[2] * 60 + $f[3]),$([int]$script:game.Played)", 10) }
    if ($d.SKY) { $f = $d.SKY.Split('|'); if ($f.Count -eq 7) { $news.w = @("z,w,$($f[0..5] -join ','),$(Get-Plain $f[6] 14)", 8) } }
    if ("$($d.NEXT)" -match '^-?\d{1,4}\|-?\d{1,4}\|\d$') { $news.e = @("z,e,$($d.NEXT.Replace('|', ','))", 10) }
    foreach ($s in $d.DAY) { $news["d$($s.Substring(0, 1))"] = @("z,d,$($s.Replace('|', ','))", 20) }
    $n = 0
    foreach ($s in $d.SKILL) { $f = $s.Split('|'); $news["k$n"] = @("z,k,$n,$($d.SKILL.Count),$($f[0]),$($f[1]),$(Get-Plain $f[2] 15)", 40); $n++ }
    if ($d.NOTE.Count) {
        $n = 0
        foreach ($s in $d.NOTE) { $f = $s.Split('|'); $news["y$n"] = @("z,y,$n,$($d.NOTE.Count),$($f[0]),$(-[int]$f[1]),$(Get-Plain $f[2] 15)", 20); $n++ }
    } else { $news.y = @('z,y,0,0,0,0,', 20) }
    $n = 0
    foreach ($i in $script:zombItems) { $news["c$n"] = @("z,c,$($script:zombListId),$n,$($script:zombItems.Count),$([int]$i.Done),$($i.Name)", 15); $n++ }
    if (-not $n) { $news.c = @("z,c,$($script:zombListId),0,0,0,", 15) }
    return $news
}

# The next few lines to send: what changed first, and only a handful at once so that Bluetooth keeps up
function Get-ZombLines([int]$most) {
    $z = $script:zomb; $now = Get-Date
    $news = Get-ZombNews
    $changed = @(); $old = @()
    foreach ($k in $news.Keys) {
        if ($z.Sent[$k] -ne $news[$k][0]) { $changed += $k } elseif (($now - $z.When[$k]).TotalSeconds -gt $news[$k][1]) { $old += $k }
    }
    foreach ($k in @(@($changed) + @($old) | Select-Object -First $most)) { $z.Sent[$k] = $news[$k][0]; $z.When[$k] = $now; $news[$k][0] }
}

# Sends the news for a while, like Send-Driving does for BeamNG
function Send-Zomboid([int]$ms, [scriptblock]$send) {
    $z = $script:zomb
    if (-not $z.Open) {
        $z.Open = $true; $z.Number = ''; $z.Sent = @{}
        if (-not $script:zombMap) {
            try {
                $folder = Split-Path (Get-FrontPath $script:game.Id)
                foreach ($up in 1..3) { if ($folder -and -not (Test-Path -LiteralPath (Join-Path $folder 'media\maps'))) { $folder = Split-Path $folder } }
                $script:zombMap = Import-ZombMap (Join-Path $folder 'media\maps\Muldraugh, KY')
                Write-Log "Zomboid: $($script:zombMap.Pieces.Count) pieces of street, $($script:zombMap.Towns.Count) towns"
            } catch { Write-Log "Zomboid: no streets for the map: $_" }
        }
    }
    try { Read-ZombList } catch { }
    $w = [Diagnostics.Stopwatch]::StartNew()
    do {
        $was = ((Get-Date) - $z.Seen).TotalSeconds -lt 6
        Read-ZombFile
        if (-not $was -and ((Get-Date) - $z.Seen).TotalSeconds -lt 6) { Write-Log 'Zomboid: the mod is sending' }
        foreach ($line in @(Get-ZombLines 6)) { & $send $line }
        foreach ($n in 1..2) { $map = Get-MapLine; if ($map) { & $send $map } }
        Pause-For ([math]::Max(10, [math]::Min(200, $ms - $w.ElapsedMilliseconds)))
    } while ($w.ElapsedMilliseconds -lt $ms -and -not $script:stop)
}

# Says that the game was closed, a few times in case it gets lost
function Get-ZombGoodbye {
    $z = $script:zomb
    if ($z.Open) {
        $z.Open = $false; $z.Until = (Get-Date).AddSeconds(12); $z.Seen = [datetime]::MinValue; $z.Data = @{}
        $script:roads = $null; $script:roadQueue.Clear(); $script:roadsSent = ''
        if ($script:zombMap) { $script:zombMap.X = [int]::MaxValue }
    }
    if ((Get-Date) -lt $z.Until) { 'z,q,0' }
}

# The newest message from the game, if there is one
function Read-Gauge {
    $from = New-Object Net.IPEndPoint ([Net.IPAddress]::Any), 0
    $newest = $null
    $drive = $null
    foreach ($n in 1..200) {
        if (-not $script:gauge.Available) { break }
        try { $b = $script:gauge.Receive([ref]$from) } catch { break }
        if ($b.Length -eq 92 -or $b.Length -eq 96) { $newest = $b }
        elseif ($b.Length -lt 300 -and $b[0] -eq 80) {
            $said = [Text.Encoding]::ASCII.GetString($b)
            if ($said -match '^PCSCANDRIVE((\|-?\d{1,9}){11})((\|-?\d{1,6}){4})?((\|-?\d{1,8}){3})?$') {
                if ($Matches[5]) { $script:place = 'O' + $Matches[5].Replace('|', ',') }
                $drive = $Matches[1]
                if ($Matches[3]) {
                    $g = $Matches[3].Substring(1).Split('|')
                    # Bumps are short too, so the biggest one counts until it's sent
                    if ([math]::Abs([int]$g[2]) -gt [math]::Abs($script:bump)) { $script:bump = [int]$g[2] }
                    $script:force = "$($g[0]),$($g[1]),$($script:bump)"
                    # Several messages can be waiting, so the crash in an older one mustn't get lost
                    $script:hit = [math]::Max($script:hit, [int]$g[3])
                }
            } elseif ($said -match '^PCSCANLIMIT\|(\d{1,5})$') { $script:limit = [int]$Matches[1] } elseif ($said -match '^PCSCANNAV((\|\d{1,7}){10})$') { $script:nav = 'n' + $Matches[1].Replace('|', ',') } elseif ($said -match '^PCSCANBRAKE((\|-?\d{1,4}){4}\|\d{1,2})$') { $script:brakes = 'b' + $Matches[1].Replace('|', ',') } elseif ($said -match '^PCSCANENGINE((\|-?\d{1,6}){7})$') { $script:engine = 'e' + $Matches[1].Replace('|', ',') } elseif ($said -match '^PCSCANFIRE\|(\d{1,9})((\|\d{1,6}){6})$') { Read-Blaze $Matches[1] $Matches[2].Substring(1).Split('|') } elseif ($said.StartsWith('PCSCANROUTE')) { Read-Route $said } elseif ($said.StartsWith('PCSCANROAD')) { Read-Road $said } elseif ($said.StartsWith('PCSCANLAND')) { Read-Land $said } else { Read-Extra $said }
        }
    }
    if ($drive) {
        $script:modSeen = $script:driveSeen = Get-Date
        $script:driveCount++
        $f = $drive.Substring(1).Split('|')
        Add-Speed ([math]::Min(1000, [int]$f[1] / 100))
        return 'D,{0},0,{1}' -f ($script:driveClock.ElapsedMilliseconds % 100000000), ($f -join ',')
    }
    # With the mod and OutGauge both on, the mod wins
    if ($newest -and ((Get-Date) - $script:modSeen).TotalSeconds -gt 2) { $script:driveSeen = Get-Date; $script:driveCount++; Add-Speed ([math]::Min(1000, [math]::Abs([BitConverter]::ToSingle($newest, 12)))); return Get-DriveLine $newest $script:driveClock.ElapsedMilliseconds }
}

# While driving, the slow readings (temperatures and so on) are taken by a second worker, so that
# the speedometer never has to wait for them
$script:worker = $null

function Start-Worker {
    if ($script:worker) { return }
    Stop-Nvidia
    $script:shared = [hashtable]::Synchronized(@{ Stop = $false; Result = $null; TempFrom = '' })
    $space = [runspacefactory]::CreateRunspace()
    $space.ApartmentState = 'MTA'
    $space.Open()
    foreach ($v in 'nvidia', 'cpuInfo', 'None', 'shared', 'zoneSeen', 'cs', 'tempNames', 'tempPrograms', 'cpuNames', 'gpuNames') { $space.SessionStateProxy.SetVariable($v, (Get-Variable $v -ValueOnly)) }
    $parts = foreach ($n in 'Int', 'Pick-Temp', 'Add-Sensors', 'Test-Zone', 'Read-Monitor', 'Read-Zones', 'Read-Temps', 'Read-OwnTemps', 'Read-Source', 'Read-Shared', 'Get-Letters', 'New-Temp', 'Find-Temps', 'Mark', 'Stop-Nvidia', 'Read-Nvidia', 'Read-All') {
        "function $n {$((Get-Command $n -CommandType Function).Definition)}"
    }
    $start = @'
$ErrorActionPreference = 'SilentlyContinue'
$script:monitor = $null; $script:monitorCheck = 0; $script:tempFound = @(0) * 9; $script:slow = @{}; $script:smi = $null; $script:smiLine = ''
$script:smiAge = [Diagnostics.Stopwatch]::StartNew()
$tick = 0
try {
    while (-not $shared.Stop) {
        $w = [Diagnostics.Stopwatch]::StartNew()
        $r = Read-All $tick
        $shared.TempFrom = $script:tempFrom
        $shared.Result = $r
        $tick++
        while (-not $shared.Stop -and $w.ElapsedMilliseconds -lt 1000) { [Threading.Thread]::Sleep(50) }
    }
} finally { Stop-Nvidia }
'@
    $shell = [powershell]::Create()
    $shell.Runspace = $space
    [void]$shell.AddScript(($parts -join "`n") + "`n" + $start)
    $script:worker = @{ Shell = $shell; Space = $space; Wait = $shell.BeginInvoke() }
}

function Stop-Worker {
    if (-not $script:worker) { return }
    $script:shared.Stop = $true
    [void]$script:worker.Wait.AsyncWaitHandle.WaitOne(5000)
    try { $script:worker.Shell.Dispose(); $script:worker.Space.Dispose() } catch { }
    $script:worker = $null
}

# Passes the game's data on until it's time for the next reading
function Send-Driving([int]$ms, [scriptblock]$send) {
    $w = [Diagnostics.Stopwatch]::StartNew()
    $next = 0
    while ($w.ElapsedMilliseconds -lt $ms -and -not $script:stop) {
        if ($w.ElapsedMilliseconds -ge $next) {
            $line = Read-Gauge
            if ($line) {
                Start-Worker
                $next = $w.ElapsedMilliseconds + 33
                & $send $line
                $g = Get-ForceLine
                $dent = Get-DentLine
                if ($dent) { & $send $dent }
                if ($g) { & $send $g }
                $blaze = Get-BlazeLine
                if ($blaze) { & $send $blaze }
                $turn = Get-NavLine
                if ($turn) { & $send $turn }
                $hot = Get-BrakeLine
                if ($hot) { & $send $hot }
                $motor = Get-EngineLine
                if ($motor) { & $send $motor }
                $sign = Get-LimitLine
                if ($sign) { & $send $sign }
                $map = Get-MapLine
                if ($map) { & $send $map }
                $more = Get-ExtraLine
                if ($more) { & $send $more }
            }
        }
        if ($script:icon) { [Windows.Forms.Application]::DoEvents() }
        [Threading.Thread]::Sleep(5)
    }
}

# ---------- background icon ----------

$script:stop = $false
$script:icon = $null
$script:updateItem = $null
$script:clicked = $false
if ($Background) {
    try {
        Add-Type -AssemblyName System.Windows.Forms, System.Drawing -ErrorAction Stop
        $picture = New-Object Drawing.Bitmap 32, 32
        $g = [Drawing.Graphics]::FromImage($picture)
        $g.SmoothingMode = 'AntiAlias'
        $orange = [Drawing.Color]::FromArgb(255, 140, 30)
        $pen = New-Object Drawing.Pen $orange, 4
        $g.DrawArc($pen, 3, 5, 26, 26, 180, 180)
        $g.DrawLine($pen, 16, 18, 23, 10)
        $g.FillEllipse((New-Object Drawing.SolidBrush $orange), 12, 14, 8, 8)
        $g.Dispose()
        $menu = New-Object Windows.Forms.ContextMenuStrip
        $script:updateItem = $menu.Items.Add('Update')
        $script:updateItem.Visible = $false
        $script:updateItem.add_Click({ $script:clicked = $true })
        $menu.Items.Add('Check for updates now').add_Click({ $script:checkAsked = $true })
        $checkItem = $menu.Items.Add('Check by itself when plugged in')
        $checkItem.Checked = -not (Test-Path -LiteralPath $noCheckFile)
        $checkItem.add_Click({
            if ($this.Checked) { [IO.File]::WriteAllText($noCheckFile, 'Delete this file to check for new versions again.') }
            else { Remove-Item -LiteralPath $noCheckFile }
            $this.Checked = -not $this.Checked
        })
        $tempsApp = Join-Path $PSScriptRoot 'Temps\PC Scanner Temps.exe'
        if (Test-Path -LiteralPath $tempsApp) { $menu.Items.Add('Real temperatures...').add_Click({ Start-Process -FilePath $tempsApp }) }
        $menu.Items.Add('Zomboid checklist...').add_Click({ try { Read-ZombList; Start-Process notepad.exe -ArgumentList ('"' + $zombList + '"') } catch { } })
        $menu.Items.Add('Stop PC Scanner').add_Click({ $script:stop = $true })
        $script:icon = New-Object Windows.Forms.NotifyIcon
        $script:icon.Icon = [Drawing.Icon]::FromHandle($picture.GetHicon())
        $script:icon.Text = 'PC Scanner'
        $script:icon.ContextMenuStrip = $menu
        $script:icon.Visible = $true
    } catch { $script:icon = $null }
}

function Set-IconText([string]$text) {
    if ($script:icon) { $script:icon.Text = $text.Substring(0, [math]::Min(62, $text.Length)) }
}

# Waits, but keeps the icon's menu working
function Pause-For([int]$ms) {
    $w = [Diagnostics.Stopwatch]::StartNew()
    do {
        if ($script:icon) { [Windows.Forms.Application]::DoEvents() }
        if ($script:stop) { return }
        # Not Start-Sleep: while that waits, Windows can throw away clicks on the icon
        [Threading.Thread]::Sleep([math]::Min(100, [math]::Max(10, $ms - $w.ElapsedMilliseconds)))
    } while ($w.ElapsedMilliseconds -lt $ms)
}

# For the screen saver on the Flipper: how long nobody has touched this PC. Goes along every five seconds,
# and right away when someone is back.
$script:idleSent = 0
function Get-Idle { if ($gameReady) { return [FrontWindow]::IdleSeconds() } return -1 }

function Get-IdleLine([int]$tick) {
    $idle = Get-Idle
    if ($idle -lt 0 -or ($tick % 5 -and -not ($idle -lt 5 -and $script:idleSent -ge 5))) { return $null }
    $script:idleSent = $idle
    return "V,$([math]::Min($idle, 999999))"
}

$script:clockSent = [datetime]::MinValue
function Get-ClockLine { return "t,$([long]((Get-Date) - [datetime]'1970-01-01').TotalSeconds)" }

# ---------- main loop ----------

Write-Host 'PC SCANNER for Cardputer' -ForegroundColor Yellow
Write-Host "$($cs.Name)  |  $(Clean $cpuInfo.Name 60)  |  $(Clean $card.Name 60)"
Write-Host 'Plug in the Cardputer and switch it on. Close this window to stop.'
Write-Host 'A Flipper Zero with PC Scanner works too: open Apps > USB > PC Scanner on it.'
Write-Host 'For Bluetooth, pair once: Windows Settings > Bluetooth > Add device > "PC Scan ..."'
Write-Host ''

Set-Content -Path $logFile -Value "PC Scanner $version log, PowerShell $($PSVersionTable.PSVersion), $($cs.Name)"
Write-Log "CPU: $($cpuInfo.Name) | GPUs: $(($cards | ForEach-Object { $_.Name }) -join '; ') | nvidia-smi: $nvidia | game mode: $gameReady | bluetooth ready: $bleReady"

[void](Clear-Leftovers)

Start-TempScan
Write-Log (Get-TempReport)
$tip = Get-TempTip
$tipFile = Join-Path $PSScriptRoot 'temp_tip.txt'
$tipWas = try { [IO.File]::ReadAllText($tipFile) } catch { '' }
if ($tip -ne $tipWas) { [IO.File]::WriteAllText($tipFile, $tip); if ($tip) { Show-Note $tip } }   # only said once

$port = $null        # USB connection
$ble = $null         # Bluetooth connection
$script:note = ''
$script:bleProblem = ''
$script:usbSeen = ''
$logged = 0
$lastNote = ''
$waits = 0

try {
while (-not $script:stop) {
    Watch-Game
    Watch-Version
    # Clicked on the PC, so it works without the Flipper too
    if ($script:clicked) {
        $script:clicked = $false
        try { Install-Newer } catch { Show-Note "The update didn't work: $_" }
    }
    if (-not $port -and -not $ble) {
        $script:note = 'waiting for the Cardputer or Flipper'
        $port = Connect-Usb
        # Searching all the time makes it hard for Windows to pair or find anything else, so after a
        # few tries this only looks about every 20 seconds
        # Flippy Claude keeps this file fresh while it has the whole Flipper on Bluetooth. The app
        # can't be open on the Flipper then, so there's nothing to look for.
        $other = Get-Item -LiteralPath (Join-Path $env:LOCALAPPDATA 'Flippy Claude\wireless') -ErrorAction Ignore
        $taken = $other -and ((Get-Date) - $other.LastWriteTime).TotalSeconds -lt 25
        if ($taken) { $waits = 0; $script:note = 'Flippy Claude has the Flipper' }
        elseif (-not $port -and ($waits -lt 5 -or $waits % 4 -eq 0)) { $ble = Connect-Ble }
        if (-not $port -and -not $ble) {
            $waits++
            $text = "Not connected: $($script:note)"
            Write-Host ("`r" + $text.PadRight(100)) -NoNewline
            if ("$($script:note)$($script:bleProblem)" -ne $lastNote -and $logged -lt 200) {
                $lastNote = "$($script:note)$($script:bleProblem)"
                Write-Log "$text | bluetooth: $($script:bleProblem) | usb devices: $($script:usbSeen)"
                $logged++
            }
            Set-IconText "PC Scanner: $($script:note)"
            Set-LinkFile 'none'
            Stop-Worker
            Stop-Nvidia   # let the graphics card rest while nobody is looking
            # Quick at first, so pulling the cable out goes to Bluetooth without a long gap
            $rest = if ($waits -lt 5) { 700 } else { 2500 }
            Pause-For $rest
            Watch-Game
            Pause-For $rest
            continue
        }
        $waits = 0
        $script:portsWere = ''
        $script:cableTries = 0
        $tick = 0
        $bye = $false
        $script:extraSent = ''
        $script:offered = ''
        $script:app = $null
        $script:clockSent = [datetime]::MinValue
        $heard = Get-Date
        if ($port) { Request-Check }
        Write-Log $(if ($port) { "connected by USB on $($port.PortName)" } else { 'connected by Bluetooth' })
    }

    $started = Get-Date
    Update-Gauge
    $driving = $script:gauge -and ((Get-Date) - $script:driveSeen).TotalSeconds -lt 2
    if ($ble -and ($cable = Find-Cable $driving)) {
        Request-Check
        Write-Log "the cable is in, so switching from Bluetooth to USB on $($cable.PortName)"
        $port = $cable
        try { $ble.Service.Dispose(); $ble.Device.Dispose() } catch { }
        $ble = $null
        # A fresh start, so the names and everything else are sent again
        $tick = 0
        $bye = $false
        $script:extraSent = ''
        $script:offered = ''
        $script:app = $null
        $script:clockSent = [datetime]::MinValue
        $heard = Get-Date
        $started = $heard
    }
    if ($script:worker) {
        if ($script:shared.Result) { $r = $script:shared.Result; $script:tempFrom = $script:shared.TempFrom }
        elseif (-not $r) { $r = @{} }
    } else { $r = Read-All $tick }
    Add-GameReading $r
    Set-GpuLast $r
    $values = foreach ($k in $order) { [math]::Max($None, (Int $r[$k])) }
    $lines = @('S,' + ($values -join ','))
    if ($script:nameWant -or ($tick % 15 -eq 0 -and ($tick -eq 0 -or -not $driving))) {
        $script:nameWant = $false
        $lines = @(('H,' + (Clean $cs.Name 20)), ('C,' + (Clean $cpuInfo.Name 26)), ('G,' + (Clean $card.Name 26)), (Get-TempLine), (Get-GpuLine)) + $lines
    }
    if ($tick % 5 -eq 0 -or $lines.Count -gt 1) { try { $lines += Get-CellLine (Read-Cell) (Get-Date) } catch { if (-not $script:cellTold) { $script:cellTold = $true; Write-Log "battery: $_" } } }
    $idleLine = Get-IdleLine $tick
    if ($idleLine) { $lines += $idleLine }
    # Game news goes every 5 seconds, or right away when something changes
    $news = "$($script:game.Id) $($script:game.Active) $($script:gauge) $($script:gaugeBusy) $driving"
    if ($tick % 5 -eq 0 -or $script:recap -or $news -ne $newsWas) {
        $lines += Get-GameLines
        if (-not $driving) { $lines += "N,$(if ($script:gauge -and -not $script:game.Active) { 0 } elseif ($script:gaugeBusy) { 2 } elseif ($script:gauge) { 1 } else { 0 })" }
        $newsWas = $news
    }
    try {
        foreach ($line in $lines) {
            if ($port) { $port.Write((Pack $line)) } else { Send-Ble $ble $line }
        }
        if ($port) {
            # time for the Flipper to answer
            if ($driving) { Send-Driving 60 { param($line) $port.Write((Pack $line)) } } else { Start-Sleep -Milliseconds 150 }
            if ($port.BytesToRead) {
                $said = $port.ReadExisting()
                if ($said -match 'BYE') { $bye = $true; throw 'the app was closed' }
                if ($said -match 'PCSCAN') { $heard = Get-Date }
                Read-App $said
                Do-Fix $said { param($body) $port.Write((Pack $body)) }
            }
            if (((Get-Date) - $heard).TotalSeconds -gt 6) { throw 'the app was closed' }
        }
        Set-LinkFile $(if ($port) { 'usb' } else { 'bluetooth' })
        if ($ble -and (Get-Kind) -eq 'Flipper') { Send-Mail $ble }
        # The Cardputer has no clock of its own
        if ($script:app -and $script:app.Api -eq 900 -and ((Get-Date) - $script:clockSent).TotalMinutes -gt 10) {
            $script:clockSent = Get-Date
            Send-Line $(if ($port) { $port } else { $ble }) (Get-ClockLine)
        }
        # Asking takes a moment, so it's done less often while driving
        if ($ble -and (-not $driving -or $tick % 2 -eq 0)) {
            # Not being able to read requests shouldn't stop the readings
            $asked = ''
            try { $asked = Read-Ble $ble } catch {
                Write-Log "could not read requests over Bluetooth: $_"
                $ble.Output = $null
            }
            Read-App $asked
            Do-Fix $asked { param($body) Send-Ble $ble $body }
        }
        if ($tick -gt 6 -or $script:agreed) { Step-Update $(if ($port) { $port } else { $ble }) }
        $status = if ($port) { "USB $($port.PortName)" } else { 'Bluetooth' }
        Show $r "Connected: $status"
        Set-IconText "PC Scanner: connected by $status"
        if ($tick -in 0, 1, 5, 20, 60) {
            $took = [int]((Get-Date) - $started).TotalMilliseconds
            $all = ($order | ForEach-Object { "$_=$(Int $r[$_])" }) -join ' '
            Write-Log "#$tick ${took}ms $status, CPU temp from $($script:tempFrom) | $all | ms: $($script:timing)"
            if ($Error.Count) { Write-Log ('last problem: ' + $Error[0]) }
        }
        if ($script:gauge) {
            $left = [math]::Max(100, 1000 - ((Get-Date) - $started).TotalMilliseconds)
            Send-Driving $left { param($line) if ($port) { $port.Write((Pack $line)) } else { Send-Ble $ble $line } }
        }
        if (Test-Zomboid) {
            if ($tick -eq 0) { $script:zomb.Sent = @{} } # it was just connected, so it knows nothing yet
            $left = [math]::Max(200, 1000 - ((Get-Date) - $started).TotalMilliseconds)
            Send-Zomboid $left { param($line) if ($port) { $port.Write((Pack $line)) } else { Send-Ble $ble $line } }
        } else {
            $line = Get-ZombGoodbye
            if ($line) { if ($port) { $port.Write((Pack $line)) } else { Send-Ble $ble $line } }
        }
    } catch {
        Write-Log "disconnected: $_"
        if ($port) { try { $port.Dispose() } catch { } }
        if ($ble) { try { $ble.Service.Dispose(); $ble.Device.Dispose() } catch { } }
        $port = $null
        $ble = $null
        if ($bye) { Set-Quiet } else { Pause-For 700 }
    }
    $Error.Clear()
    $tick++
    $wait = 1000 - ((Get-Date) - $started).TotalMilliseconds
    Pause-For ([math]::Max(50, $wait))
}
} finally {
    Stop-Worker
    if ($script:gauge) { $script:gauge.Close() }
    Stop-Nvidia
    if ($port) { try { $port.Dispose() } catch { } }
    if ($ble) { try { $ble.Service.Dispose(); $ble.Device.Dispose() } catch { } }
    if ($script:icon) { $script:icon.Visible = $false; $script:icon.Dispose() }
}
