$ErrorActionPreference = 'Stop'
$gameName = 'PenDriverPro-Win64-Shipping'
$uevrDir = Join-Path (Split-Path $PSScriptRoot) 'UEVR'
$delay = 10

$command = @($args)
if ($command.Count -ge 2 -and $command[0] -eq '-delay') {
    $delay = [int]$command[1]
    $command = @($command | Select-Object -Skip 2)
}

function Get-Game { Get-Process $gameName -ErrorAction SilentlyContinue | Select-Object -First 1 }

function Test-Backend($Game) {
    try { [bool]($Game.Modules | Where-Object ModuleName -eq 'UEVRBackend.dll') } catch { $false }
}

function Test-HeadsetReady {
    $runtime = (Get-ItemProperty 'HKLM:\SOFTWARE\Khronos\OpenXR\1' -ErrorAction SilentlyContinue).ActiveRuntime
    if ($runtime -notmatch 'steamxr') { return $true }
    [bool](Get-Process vrcompositor -ErrorAction SilentlyContinue)
}

try {
    $lock = New-Object Threading.Mutex($false, 'PacificDriveVR')
    try { $first = $lock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $first = $true }

    $injector = Join-Path $uevrDir 'UEVRInjector.exe'
    $ready = Test-Path $injector

    if (-not (Get-Game)) {
        Write-Host 'Starting Pacific Drive...'
        if ($command.Count) {
            $start = @{ FilePath = $command[0]; WorkingDirectory = Split-Path $command[0] }
            $rest = @($command | Select-Object -Skip 1 | ForEach-Object { if ($_ -match '\s') { "`"$_`"" } else { $_ } })
            if ($rest.Count) { $start.ArgumentList = $rest }
            Start-Process @start
        } else {
            Start-Process 'steam://rungameid/1458140'
        }
    }
    if (-not $ready) { throw 'UEVR is not installed, the game stays on the screen. Run Install.cmd.' }

    $deadline = (Get-Date).AddMinutes(5)
    $seen = $false
    while (-not ($game = Get-Game) -or $game.MainWindowHandle -eq 0) {
        if ($seen -and -not $game) { exit 0 }
        $seen = [bool]$game
        if ((Get-Date) -gt $deadline) { throw 'The game window did not appear in 5 minutes.' }
        Start-Sleep 1
    }
    if (-not $first) {
        Write-Host 'Another Start-VR window turns VR on.'
        $game.WaitForExit()
        exit 0
    }
    if (Test-Backend $game) { Write-Host 'VR is already on.'; exit 0 }

    Write-Host "The game is running. VR turns on in $delay s."
    Start-Sleep $delay

    if (-not (Test-HeadsetReady)) { Write-Host 'Waiting for the headset in SteamVR. Without it the game stays on the screen.' }
    while (-not (Test-HeadsetReady)) {
        if ($game.HasExited) { exit 0 }
        Start-Sleep 2
    }
    if ($game.HasExited) { exit 0 }

    $own = Start-Process $injector -WorkingDirectory $uevrDir -ArgumentList "--attach=$gameName.exe" -PassThru
    $deadline = (Get-Date).AddSeconds(60)
    do {
        Start-Sleep 1
        $game.Refresh()
        if ($game.HasExited) { throw 'The game closed while VR was turning on.' }
        $loaded = Test-Backend $game
    } until ($loaded -or (Get-Date) -gt $deadline)
    if (-not $loaded) { throw 'UEVR did not load into the game.' }

    Write-Host 'VR is on. This window closes together with the game.'
    $game.WaitForExit()
    if (-not $own.HasExited) { [void]$own.CloseMainWindow() }
} catch {
    Write-Host "Error: $_"
    exit 1
}
