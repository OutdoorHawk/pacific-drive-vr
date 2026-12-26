param([string]$ProfileDir = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping")
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$source = Join-Path $repo 'mod\profile\plugins\pacific_drive_plugin.dll'
$folder = Join-Path $ProfileDir 'plugins'
$target = Join-Path $folder 'pacific_drive_plugin.dll'

Get-ChildItem $folder -Filter 'pacific_drive_plugin.*.old' | ForEach-Object {
    try { Remove-Item -Force $_.FullName -ErrorAction Stop } catch { "Still in use: $($_.Name)" }
}
$old = Join-Path $folder "pacific_drive_plugin.$(Get-Date -Format 'yyyyMMdd-HHmmss').old"
$fresh = "$target.new"
Copy-Item -Force $source $fresh
if (Test-Path $target) { Move-Item -Force $target $old }
try { Move-Item $fresh $target } catch { Move-Item $old $target; throw }
Copy-Item -Force (Join-Path $repo 'mod\scripts\*.lua') (Join-Path $ProfileDir 'scripts')
if ((Get-FileHash $source).Hash -ne (Get-FileHash $target).Hash) { throw 'Plugin was not replaced.' }
'Ready. In the game: UEVR menu - PluginLoader - Reload Plugins.'
