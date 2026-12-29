# Puts PC Scanner on an M5Stack Cardputer (the first time) and the PC program on this PC.
# After that they keep each other up to date. It needs no admin rights and downloads nothing.
param([switch]$Again)   # -Again puts it on the Cardputer even if it's already there
$ErrorActionPreference = 'Stop'
$files = $PSScriptRoot
function Say([string]$text, [string]$color = 'Gray') { Write-Host "    $text" -ForegroundColor $color }

function Find-Card {
    foreach ($d in @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE '%VID_303A&PID_1001%'")) {
        if ($d.DeviceID -match 'MI_00' -and $d.Name -match '\((COM\d+)\)') { return $Matches[1] }
    }
    return $null
}

$build = 21   # goes up with every new version for the Cardputer

# The build of PC Scanner that's on it, 1 for the first one, or nothing if it has something else
function Get-CardBuild([string]$name) {
    $port = New-Object IO.Ports.SerialPort $name, 115200
    $port.DtrEnable = $true; $port.WriteTimeout = 1000
    try {
        $port.Open()
        $said = ''
        foreach ($try in 1..4) {
            $port.Write("Q,1*4C`n")
            foreach ($i in 1..8) {
                Start-Sleep -Milliseconds 100
                $said += $port.ReadExisting()
                if ($said -match 'PCSCAN3 900 \d+\.\d+[^\r\n]*[\r\n]') { if ($Matches[0] -match ' b(\d+)') { return [int]$Matches[1] } else { return 1 } }
            }
        }
    } finally { try { $port.Dispose() } catch { } }
    return $null
}

Write-Host ''
Write-Host '  PC SCANNER for Cardputer' -ForegroundColor DarkYellow
Write-Host ''
$bad = $false
try {
    # The PC program would be using the port
    Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -like '*PC_Scanner.ps1*' } |
        ForEach-Object {
            # Its graphics card helper has to go too, or that can hold on to the BeamNG port
            Get-CimInstance Win32_Process -Filter "Name='nvidia-smi.exe' AND ParentProcessId=$($_.ProcessId)" |
                ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
            Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue
        }
    Start-Sleep -Milliseconds 700
    $name = Find-Card
    if (-not $name) {
        Say "I don't see a Cardputer. Plug it in with a USB cable and switch it on." Yellow
        Say 'Waiting for it for a minute...'
        foreach ($i in 1..60) { Start-Sleep -Seconds 1; $name = Find-Card; if ($name) { break } }
    }
    if (-not $name) { Say 'Still nothing, so only the PC part gets installed.' Yellow; $bad = $true }
    else {
        Say "Found the Cardputer on $name"
        $have = $null
        try { $have = Get-CardBuild $name } catch { throw "something else is using the Cardputer. Close other programs that use it, like M5Burner or Arduino, then try again ($_)" }
        $tool = Join-Path $files 'esptool.exe'
        $app = Join-Path $files 'pc_scanner_cardputer.bin'
        $how = '--chip', 'esp32s3', '--port', $name, '--baud', '921600', '--after', 'hard_reset', 'write_flash'
        if ($have -ge $build -and -not $Again) { Say 'It already has the newest PC Scanner' Green }
        elseif ($have -and -not $Again) { # only the app, so the settings and Bluetooth pairing stay
            Say 'Updating the Cardputer. Leave it plugged in...'
            & $tool @how 0xf000 (Join-Path $files 'cardputer_start.bin') 0x20000 $app | Out-Host
            if ($LASTEXITCODE) { throw "the Cardputer didn't take it. Unplug it, plug it back in and try again" }
            Say 'The Cardputer is done' Green
        } else {
            Write-Host ''
            Say 'This replaces what is on the Cardputer now. Its SD card is left alone.' Yellow
            Say 'It is made for the Cardputer Adv. On the older Cardputer the keys will not work.' Yellow
            Say 'Other ESP32 boards look the same to Windows, so unplug those first.' Yellow
            $yes = Read-Host '    Go ahead? (y/n)'
            if ($yes -notmatch '^\s*y') { throw 'stopped, nothing was changed' }
            Say 'Installing on the Cardputer. Leave it plugged in...'
            & $tool @how 0x0 (Join-Path $files 'cardputer_full.bin') | Out-Host
            if ($LASTEXITCODE) { throw "the Cardputer didn't take it. Hold its G0 button while plugging it in, then try again" }
            Say 'The Cardputer is done' Green
        }
    }
    Write-Host ''
    & (Join-Path $files 'Installer.ps1') -Pc -BeamNG -Zomboid
} catch { $bad = $true; Write-Host ''; Say "Problem: $_" Red }
Write-Host ''
if (-not $bad) { Say 'All done! The Cardputer shows this PC in a few seconds.' Green; Say 'Press H on it to see what the keys do.' }
Write-Host ''
