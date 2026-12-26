param([Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$dist = Join-Path $repo 'dist'
$name = "PacificDriveVR-$Version"
$stage = Join-Path $dist "PacificDriveVR"
$zip = Join-Path $dist "$name.zip"

if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
if (Test-Path $zip) { Remove-Item -Force $zip }
New-Item -ItemType Directory -Force "$stage\tools", "$stage\mod" | Out-Null

'Install.cmd', 'Uninstall.cmd', 'Start-VR.cmd' | ForEach-Object { Copy-Item "$repo\$_" $stage }
Copy-Item "$repo\docs\package\*.txt" $stage
Copy-Item "$repo\LICENSE" "$stage\LICENSE.txt"
'Install.ps1', 'Uninstall.ps1', 'Install-Mod.ps1', 'Get-UEVR.ps1', 'Set-Bindings.ps1', 'Start-VR.ps1' |
    ForEach-Object { Copy-Item "$PSScriptRoot\$_" "$stage\tools" }
'profile', 'scripts', 'steamvr' | ForEach-Object { Copy-Item -Recurse "$repo\mod\$_" "$stage\mod" }
Copy-Item "$repo\plugin\LICENSE.txt" "$stage\mod\LICENSE-plugin.txt"
Set-Content "$stage\version.txt" $Version -Encoding ASCII

Compress-Archive $stage $zip
Remove-Item -Recurse -Force $stage
Get-Item $zip | Select-Object FullName, Length, @{ n = 'SHA256'; e = { (Get-FileHash $_.FullName).Hash } } | Format-List
