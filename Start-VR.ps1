param([int]$HeadsetTimeoutMin = 20, [int]$InjectDelaySec = 40)
$ErrorActionPreference = 'Stop'
$gameName = 'PenDriverPro-Win64-Shipping'
$steamExe = 'D:\Steam\steam.exe'
$uevrDir = Join-Path $PSScriptRoot 'UEVR'

Write-Host 'Waiting for the headset: connect Steam Frame to this PC...'
$deadline = (Get-Date).AddMinutes($HeadsetTimeoutMin)
while (-not (Get-Process vrcompositor -ErrorAction SilentlyContinue)) {
    if ((Get-Date) -gt $deadline) { Write-Host 'SteamVR did not start. Stopping.'; exit 1 }
    Start-Sleep 2
}
Write-Host 'SteamVR is running.'

if (-not (Get-Process $gameName -ErrorAction SilentlyContinue)) {
    Write-Host 'Starting Pacific Drive...'
    Start-Process $steamExe -ArgumentList '-applaunch', '1458140'
}

$deadline = (Get-Date).AddMinutes(5)
do {
    if ((Get-Date) -gt $deadline) { Write-Host 'Game window not found. Stopping.'; exit 1 }
    Start-Sleep 2
    $game = Get-Process $gameName -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
} until ($game)

Write-Host "Game window found. Injecting UEVR in $InjectDelaySec s..."
Start-Sleep $InjectDelaySec
if ($game.HasExited) { Write-Host 'The game closed before injection.'; exit 1 }

Start-Process (Join-Path $uevrDir 'UEVRInjector.exe') -WorkingDirectory $uevrDir -ArgumentList "--attach=$gameName.exe"

$deadline = (Get-Date).AddSeconds(60)
do {
    Start-Sleep 2
    $game.Refresh()
    if ($game.HasExited) { Write-Host 'The game closed during injection.'; exit 1 }
    $loaded = $game.Modules | Where-Object ModuleName -eq 'UEVRBackend.dll'
} until ($loaded -or (Get-Date) -gt $deadline)
if ($loaded) { Write-Host 'UEVR is loaded into the game.' } else { Write-Host 'UEVR did not load.'; exit 1 }
