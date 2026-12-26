param([switch]$Clean)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$source = Join-Path $repo 'plugin'
$build = Join-Path $repo 'build'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio Build Tools with C++ are required.' }
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
& $cmake -S $source -B $build -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE) { throw 'Configure failed.' }
& $cmake --build $build --config Release --target pacific_drive_plugin
if ($LASTEXITCODE) { throw 'Build failed.' }

$target = Join-Path $repo 'mod\profile\plugins\pacific_drive_plugin.dll'
Copy-Item -Force "$build\Release\pacific_drive_plugin.dll" $target
Get-Item $target | Select-Object FullName, Length, LastWriteTime | Format-List
