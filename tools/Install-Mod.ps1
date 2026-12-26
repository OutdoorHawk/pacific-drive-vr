param(
    [string]$Version,
    [string]$Backup,
    [switch]$KeepSettings,
    [switch]$List,
    [string]$ProfileDir = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping"
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$backupRoot = Join-Path $repo 'backups'
$manifestName = 'installed-files.txt'
$settingsFiles = 'config.txt', 'cameras.txt', 'cvars_data.txt', 'user_script.txt', 'pacific_drive_plugin.ini'

if ($List) {
    'Versions:'
    git -C $repo tag --list 'v*' --sort=-v:refname
    'Backups:'
    if (Test-Path $backupRoot) { Get-ChildItem $backupRoot -Directory | Sort-Object Name -Descending | ForEach-Object Name }
    exit
}
if ($Version -and $Backup) { throw 'Use either -Version or -Backup.' }
if (Get-Process PenDriverPro-Win64-Shipping -ErrorAction SilentlyContinue) { throw 'Close the game first.' }

$stage = Join-Path ([IO.Path]::GetTempPath()) "pacific-drive-vr-$([Guid]::NewGuid())"
New-Item -ItemType Directory -Force $stage | Out-Null
try {
    if ($Backup) {
        $from = Join-Path $backupRoot $Backup
        if (-not (Test-Path $from)) { throw "Backup not found: $Backup" }
        Copy-Item -Recurse -Force "$from\*" $stage
        $label = "backup $Backup"
    } else {
        if ($Version) {
            $zip = "$stage.zip"
            git -C $repo archive --format=zip -o $zip $Version mod
            if ($LASTEXITCODE) { throw "Version not found: $Version" }
            Expand-Archive $zip "$stage-src"
            Remove-Item $zip
            $mod = "$stage-src\mod"
            $label = $Version
        } else {
            $mod = Join-Path $repo 'mod'
            $label = 'working copy'
        }
        Copy-Item -Recurse -Force "$mod\profile\*" $stage
        New-Item -ItemType Directory -Force "$stage\scripts" | Out-Null
        Copy-Item -Force "$mod\scripts\*.lua" "$stage\scripts"
    }
    if (-not (Test-Path "$stage\plugins\pacific_drive_plugin.dll")) { throw "No plugin DLL in $label." }

    $manifest = Join-Path $ProfileDir $manifestName
    $previous = @(if (Test-Path $manifest) { Get-Content $manifest | Select-Object -Skip 1 })

    if (Test-Path $ProfileDir) {
        $name = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
        $to = Join-Path $backupRoot $name
        New-Item -ItemType Directory -Force $to | Out-Null
        Get-ChildItem $ProfileDir | Where-Object Name -ne 'log.txt' | Copy-Item -Destination $to -Recurse -Force
        "Backup: $name"
    } else {
        New-Item -ItemType Directory -Force $ProfileDir | Out-Null
    }

    $root = (Get-Item -LiteralPath $stage).FullName
    $files = @(Get-ChildItem $root -Recurse -File | ForEach-Object { $_.FullName.Substring($root.Length + 1) } | Where-Object { $_ -ne $manifestName })
    foreach ($file in $previous) {
        $old = Join-Path $ProfileDir $file
        if ($files -notcontains $file -and (Test-Path $old)) { Remove-Item -Force $old; "Removed: $file" }
    }
    foreach ($file in $files) {
        $target = Join-Path $ProfileDir $file
        if ($KeepSettings -and $settingsFiles -contains $file -and (Test-Path $target)) { continue }
        New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
        Copy-Item -Force (Join-Path $root $file) $target
    }
    @($label) + $files | Set-Content $manifest -Encoding UTF8
    "Installed: $label ($($files.Count) files)"
} finally {
    Remove-Item -Recurse -Force $stage, "$stage-src", "$stage.zip" -ErrorAction SilentlyContinue
}
