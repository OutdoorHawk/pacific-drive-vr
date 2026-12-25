$ErrorActionPreference = 'Stop'
if (Get-Process PenDriverPro-Win64-Shipping -ErrorAction SilentlyContinue) { throw 'Close the game first.' }
$ini = "$env:LOCALAPPDATA\PenDriverPro\Saved\Config\WindowsNoEditor\GameUserSettings.ini"
$backup = Join-Path $PSScriptRoot 'GameUserSettings.backup.ini'
if (-not (Test-Path $backup)) { Copy-Item $ini $backup }
$values = [ordered]@{
    'DLSSMode' = '3'
    'CrosshairFadeTime' = '100000.000000'
    'sg.ViewDistanceQuality' = '1'
    'sg.AntiAliasingQuality' = '1'
    'sg.ShadowQuality' = '1'
    'sg.PostProcessQuality' = '1'
    'sg.TextureQuality' = '3'
    'sg.EffectsQuality' = '1'
    'sg.FoliageQuality' = '1'
    'sg.ShadingQuality' = '1'
}
$section = '[/Script/PenDriverPro.DrivingGameUserSettings]'
$text = [IO.File]::ReadAllText($ini)
foreach ($k in $values.Keys) {
    $pattern = '(?m)^' + [regex]::Escape($k) + '=[^\r\n]*'
    if ($text -notmatch $pattern) {
        if ($k -like 'sg.*' -or -not $text.Contains($section)) { throw "Key not found: $k" }
        $text = $text.Replace($section, "$section`r`n$k=")
    }
    $text = $text -replace $pattern, "$k=$($values[$k])"
}
[IO.File]::WriteAllText($ini, $text)
Select-String $ini -Pattern '^(DLSSMode|CrosshairFadeTime|sg\.)' | ForEach-Object Line
"Backup: $backup"

$uevr = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping\config.txt"
$uevrBackup = Join-Path $PSScriptRoot 'uevr-config.backup.txt'
if (-not (Test-Path $uevrBackup)) { Copy-Item $uevr $uevrBackup }
$uevrValues = [ordered]@{
    'VR_RenderingMethod' = '0'
    'OpenXR_ResolutionScale' = '1.006000'
}
$text = [IO.File]::ReadAllText($uevr)
foreach ($k in $uevrValues.Keys) {
    $pattern = '(?m)^' + [regex]::Escape($k) + '=[^\r\n]*'
    if ($text -notmatch $pattern) { throw "Key not found: $k" }
    $text = $text -replace $pattern, "$k=$($uevrValues[$k])"
}
[IO.File]::WriteAllText($uevr, $text)
Select-String $uevr -Pattern '^(VR_RenderingMethod|OpenXR_ResolutionScale|VR_AimMethod)=' | ForEach-Object Line
