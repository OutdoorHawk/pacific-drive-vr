param([switch]$Yes, [string]$ProfileDir = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping")
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot

try {
    if (Get-Process PenDriverPro-Win64-Shipping -ErrorAction SilentlyContinue) { throw 'Close the game first.' }

    '1. UEVR'
    & "$PSScriptRoot\Get-UEVR.ps1" -Yes:$Yes
    if (-not (Test-Path "$env:ProgramFiles\dotnet\shared\Microsoft.WindowsDesktop.App\6.*")) {
        'UEVR needs .NET 6 Desktop Runtime (x64): https://dotnet.microsoft.com/download/dotnet/6.0'
    }

    ''
    '2. Mod'
    $known = Test-Path (Join-Path $ProfileDir 'installed-files.txt')
    & "$PSScriptRoot\Install-Mod.ps1" -ProfileDir $ProfileDir -KeepSettings:$known

    ''
    '3. Steam Frame controllers'
    if (-not (Test-Path "$env:LOCALAPPDATA\openvr\openvrpaths.vrpath")) {
        'SteamVR is not installed, skipped.'
    } else {
        if ((Get-Process vrserver -ErrorAction SilentlyContinue) -and -not $Yes) {
            [void](Read-Host 'Close SteamVR and press Enter')
        }
        try { & "$PSScriptRoot\Set-Bindings.ps1" } catch { "Bindings were not installed: $_" }
    }

    $option = "`"$root\Start-VR.cmd`" %command%"
    ''
    'Done. To start the game in VR with the usual Play button, open in Steam:'
    'Pacific Drive - Properties - General - Launch options, and paste this line:'
    ''
    "    $option"
    ''
    try { Set-Clipboard $option; 'The line is already in the clipboard.' } catch {}
    'Or start Start-VR.cmd from this folder. Do not move the folder after that.'
} catch {
    "Install failed: $_"
    exit 1
}
