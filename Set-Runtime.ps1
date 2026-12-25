param([ValidateSet('OpenXR', 'OpenVR')][string]$Runtime = 'OpenXR')
$ErrorActionPreference = 'Stop'
$injector = Join-Path $PSScriptRoot 'UEVR\UEVRInjector.exe'
if (Get-Process UEVRInjector -ErrorAction SilentlyContinue | Where-Object Path -eq $injector) { throw 'Close UEVRInjector first.' }

$settings = "$env:LOCALAPPDATA\praydog\UEVRInjector_Path_byvzqk30p1jbmxo213k5mt2uojrsefuu\1.0.0.0\user.config"
[xml]$xml = Get-Content $settings -Raw
$group = $xml.configuration.userSettings.'UEVR.MainWindowSettings'.setting
($group | Where-Object name -eq 'OpenXRRadio').value = [string]($Runtime -eq 'OpenXR')
($group | Where-Object name -eq 'OpenVRRadio').value = [string]($Runtime -eq 'OpenVR')
$xml.Save($settings)

$config = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping\config.txt"
$dll = if ($Runtime -eq 'OpenXR') { 'openxr_loader.dll' } else { 'openvr_api.dll' }
$text = [IO.File]::ReadAllText($config) -replace 'Frontend_RequestedRuntime=\S+', "Frontend_RequestedRuntime=$dll"
[IO.File]::WriteAllText($config, $text)

$group | Where-Object name -match 'Radio' | ForEach-Object { "$($_.name)=$($_.value)" }
Select-String $config -Pattern 'RequestedRuntime' | ForEach-Object Line
