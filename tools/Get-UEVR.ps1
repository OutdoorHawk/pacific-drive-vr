param([switch]$Yes)
$ErrorActionPreference = 'Stop'
$url = 'https://github.com/praydog/UEVR/releases/download/1.05/UEVR.zip'
$hash = 'AF4F2F91306802D7EE4E8497D483A547AC8E9A3067DBAFB81324100524215D3C'
$target = Join-Path (Split-Path $PSScriptRoot) 'UEVR'

function Set-OpenXR {
    @'
<?xml version="1.0" encoding="utf-8"?>
<configuration>
  <configSections>
    <sectionGroup name="userSettings" type="System.Configuration.UserSettingsGroup, System.Configuration.ConfigurationManager, Version=6.0.0.0, Culture=neutral, PublicKeyToken=cc7b13ffcd2ddd51">
      <section name="UEVR.MainWindowSettings" type="System.Configuration.ClientSettingsSection, System.Configuration.ConfigurationManager, Version=6.0.0.0, Culture=neutral, PublicKeyToken=cc7b13ffcd2ddd51" allowExeDefinition="MachineToLocalUser" requirePermission="false" />
    </sectionGroup>
  </configSections>
  <userSettings>
    <UEVR.MainWindowSettings>
      <setting name="OpenXRRadio" serializeAs="String">
        <value>True</value>
      </setting>
      <setting name="OpenVRRadio" serializeAs="String">
        <value>False</value>
      </setting>
    </UEVR.MainWindowSettings>
  </userSettings>
</configuration>
'@ | Set-Content (Join-Path $target 'UEVRInjector.dll.config') -Encoding UTF8
}

if (Test-Path (Join-Path $target 'UEVRBackend.dll')) { Set-OpenXR; return 'UEVR is already here.' }
"UEVR 1.05 is needed (7 MB): $url"
if (-not $Yes -and (Read-Host 'Download it now? [Y/n]') -match '^\s*n') {
    throw "Unpack UEVR 1.05 into $target and run the install again."
}

$zip = Join-Path ([IO.Path]::GetTempPath()) "uevr-$([Guid]::NewGuid()).zip"
try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest $url -OutFile $zip -UseBasicParsing
    if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $hash) { throw 'The downloaded UEVR file is damaged.' }
    Expand-Archive $zip $target -Force
} finally {
    Remove-Item $zip -Force -ErrorAction SilentlyContinue
}
if (-not (Test-Path (Join-Path $target 'UEVRInjector.exe'))) { throw 'UEVR was not unpacked. Check the antivirus.' }
Set-OpenXR
"UEVR is ready: $target"
