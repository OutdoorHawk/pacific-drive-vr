$ErrorActionPreference = 'Stop'
if (Get-Process PenDriverPro-Win64-Shipping -ErrorAction SilentlyContinue) { throw 'Close the game first.' }
$ini = "$env:LOCALAPPDATA\PenDriverPro\Saved\Config\WindowsNoEditor\GameUserSettings.ini"
$backup = Join-Path $PSScriptRoot 'GameUserSettings.backup.ini'
if (-not (Test-Path $backup)) { Copy-Item $ini $backup }
$values = [ordered]@{
    'DLSSMode' = '3'
    'sg.ViewDistanceQuality' = '1'
    'sg.AntiAliasingQuality' = '2'
    'sg.ShadowQuality' = '1'
    'sg.PostProcessQuality' = '1'
    'sg.TextureQuality' = '3'
    'sg.EffectsQuality' = '1'
    'sg.FoliageQuality' = '1'
    'sg.ShadingQuality' = '1'
}
$text = [IO.File]::ReadAllText($ini)
foreach ($k in $values.Keys) {
    $pattern = '(?m)^' + [regex]::Escape($k) + '=[^\r\n]*'
    if ($text -notmatch $pattern) { throw "Key not found: $k" }
    $text = $text -replace $pattern, "$k=$($values[$k])"
}
[IO.File]::WriteAllText($ini, $text)
Select-String $ini -Pattern '^(DLSSMode|sg\.)' | ForEach-Object Line
"Backup: $backup"
