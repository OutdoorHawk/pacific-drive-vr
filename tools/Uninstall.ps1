param([string]$ProfileDir = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping")
$ErrorActionPreference = 'Stop'
if (Get-Process PenDriverPro-Win64-Shipping -ErrorAction SilentlyContinue) { 'Close the game first.'; exit 1 }

$manifest = Join-Path $ProfileDir 'installed-files.txt'
if (Test-Path $manifest) {
    $to = Join-Path (Split-Path $PSScriptRoot) "backups\$(Get-Date -Format 'yyyyMMdd-HHmmss-fff')"
    New-Item -ItemType Directory -Force $to | Out-Null
    foreach ($file in Get-Content $manifest | Select-Object -Skip 1) {
        $path = Join-Path $ProfileDir $file
        if (-not (Test-Path $path)) { continue }
        $copy = Join-Path $to $file
        New-Item -ItemType Directory -Force (Split-Path $copy) | Out-Null
        Move-Item -Force $path $copy
    }
    Move-Item -Force $manifest $to
    "Mod files are removed. Copy: $to"
} else {
    'The mod is not installed.'
}
if (Test-Path "$env:LOCALAPPDATA\openvr\openvrpaths.vrpath") {
    try { & "$PSScriptRoot\Set-Bindings.ps1" -Remove } catch { "Bindings were not removed: $_" }
}
'Clear the launch options of Pacific Drive in Steam. After that this folder can be deleted.'
