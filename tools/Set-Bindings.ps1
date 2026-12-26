param(
    [switch]$Remove,
    [string]$SettingsPath,
    [string]$InputDir = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'steamvr\input')
)
$ErrorActionPreference = 'Stop'
$app = '1458140'
$steamvr = '250820'
$key = "frame_controller_${steamvr}_CurrentURL_openxr"
$oldKey = "frame_controller_${app}_CurrentURL_openxr"
$name = "steam.app.${app}_frame_controller.json"

if (-not $SettingsPath) {
    $paths = Get-Content -Raw "$env:LOCALAPPDATA\openvr\openvrpaths.vrpath" | ConvertFrom-Json
    $SettingsPath = Join-Path $paths.config[0] 'steamvr.vrsettings'
}
if (Get-Process vrserver -ErrorAction SilentlyContinue) { throw 'Close SteamVR first.' }

$text = [IO.File]::ReadAllText($SettingsPath)
$text | ConvertFrom-Json | Out-Null
$result = [regex]::Replace($text, "\s*`"(?:$key|$oldKey)`"\s*:\s*`"[^`"]*`"\s*,?", '')
$result = [regex]::Replace($result, ',(\s*\})', '$1')

if (-not $Remove) {
    New-Item -ItemType Directory -Force $InputDir | Out-Null
    $target = Join-Path $InputDir $name
    Copy-Item -Force (Join-Path (Split-Path $PSScriptRoot) "mod\steamvr\$name") $target
    $url = 'file:///' + $target.Replace('\', '/')
    $entry = "`n      `"$key`" : `"$url`""
    $section = [regex]"`"steam\.app\.$app`"\s*:\s*\{(\s*\})?"
    $match = $section.Match($result)
    if ($match.Success) {
        $tail = if ($match.Groups[1].Success) { "$entry`n   }" } else { "$entry," }
        $open = $match.Index + $match.Value.IndexOf('{') + 1
        $result = $result.Substring(0, $open) + $tail + $result.Substring($match.Index + $match.Length)
    } else {
        $open = $result.IndexOf('{') + 1
        $comma = if (($result | ConvertFrom-Json).PSObject.Properties.Name) { ',' } else { '' }
        $result = $result.Substring(0, $open) + "`n   `"steam.app.$app`" : {$entry`n   }$comma" + $result.Substring($open)
    }
}
$saved = ($result | ConvertFrom-Json)."steam.app.$app".$key
if ([bool]$saved -eq [bool]$Remove) { throw 'Settings were not updated.' }
Copy-Item -Force $SettingsPath "$SettingsPath.pacific-drive-backup"
[IO.File]::WriteAllText($SettingsPath, $result, (New-Object Text.UTF8Encoding $false))
if ($Remove) { 'Default bindings restored.' } else { "Bindings: $saved" }
