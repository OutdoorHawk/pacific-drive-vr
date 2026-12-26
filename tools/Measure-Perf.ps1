param(
    [string]$ProcessName = 'PenDriverPro-Win64-Shipping',
    [string]$ProfileDir = "$env:APPDATA\UnrealVRMod\PenDriverPro-Win64-Shipping",
    [int]$MaxSeconds = 3600
)
$ErrorActionPreference = 'Stop'
[Threading.Thread]::CurrentThread.CurrentCulture = [Globalization.CultureInfo]::InvariantCulture

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class ThreadNames {
    [DllImport("kernel32.dll")] static extern IntPtr OpenThread(uint access, bool inherit, uint id);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll")] static extern int GetThreadDescription(IntPtr thread, out IntPtr text);
    [DllImport("kernel32.dll")] static extern IntPtr LocalFree(IntPtr memory);
    public static string Get(int id) {
        IntPtr handle = OpenThread(0x0800, false, (uint)id);
        if (handle == IntPtr.Zero) return "";
        try {
            IntPtr text;
            if (GetThreadDescription(handle, out text) < 0) return "";
            string name = Marshal.PtrToStringUni(text);
            LocalFree(text);
            return name;
        } finally { CloseHandle(handle); }
    }
}
'@

$repo = Split-Path $PSScriptRoot
$UevrLog = Join-Path $ProfileDir 'log.txt'
$meter = Join-Path $ProfileDir 'scripts\perf_log.lua'
Copy-Item -Force (Join-Path $repo 'mod\dev\perf_log.lua') $meter
$steamvr = Join-Path (Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamPath 'config\steamvr.vrsettings'
$outDir = Join-Path $repo 'perf'
New-Item -ItemType Directory -Force $outDir | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$csv = Join-Path $outDir "$stamp.csv"

Write-Host "Waiting for $ProcessName..."
while (-not ($game = Get-Process $ProcessName -ErrorAction SilentlyContinue | Select-Object -First 1)) { Start-Sleep 1 }
Write-Host "Recording. Close the game to finish. File: $csv"

$names = @{}
$before = @{}
$clock = [Diagnostics.Stopwatch]::StartNew()
$rows = New-Object Collections.Generic.List[object]
$last = 0.0

while (-not $game.HasExited -and $clock.Elapsed.TotalSeconds -lt $MaxSeconds) {
    Start-Sleep -Milliseconds 850
    $game.Refresh()
    if ($game.HasExited) { break }
    $now = $clock.Elapsed.TotalSeconds
    $span = $now - $last
    $last = $now

    $load = foreach ($thread in $game.Threads) {
        try {
            $cpu = $thread.TotalProcessorTime.TotalSeconds
            $id = $thread.Id
            if ($before.ContainsKey($id)) { [pscustomobject]@{ Id = $id; Load = 100 * ($cpu - $before[$id]) / $span } }
            $before[$id] = $cpu
        } catch {}
    }
    if (-not $load) { continue }
    $top = @($load | Sort-Object Load -Descending | Select-Object -First 5)
    foreach ($t in $top) { if (-not $names[$t.Id]) { $names[$t.Id] = [ThreadNames]::Get($t.Id) } }

    $gpu = (& nvidia-smi --query-gpu=utilization.gpu,clocks.gr,power.draw,memory.used,temperature.gpu --format=csv,noheader,nounits | Select-Object -First 1) -split ',\s*'
    $refresh = ''
    try { $refresh = [math]::Round((Get-Content $steamvr -Raw | ConvertFrom-Json).steamvr.preferredRefreshRate) } catch {}

    $row = [pscustomobject]@{
        Time = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
        GpuLoad = [double]$gpu[0]; GpuMHz = [double]$gpu[1]; GpuW = [double]$gpu[2]; VramMB = [double]$gpu[3]; GpuC = [double]$gpu[4]
        Hz = $refresh
        CpuCores = [math]::Round(($load | Measure-Object Load -Sum).Sum / 100, 1)
        TopThread = [math]::Round($top[0].Load)
        Threads = ($top | ForEach-Object { "$(if ($names[$_.Id]) { $names[$_.Id] } else { $_.Id }):$([math]::Round($_.Load))" }) -join ' | '
    }
    $rows.Add($row)
    $row | Export-Csv $csv -Append -NoTypeInformation -Encoding UTF8
}

Remove-Item -Force $meter -ErrorAction SilentlyContinue
$frames = @{}
if (Test-Path $UevrLog) {
    $stream = [IO.File]::Open($UevrLog, 'Open', 'Read', 'ReadWrite,Delete')
    $lines = (New-Object IO.StreamReader $stream).ReadToEnd() -split '\r?\n'
    $stream.Dispose()
    foreach ($line in $lines) {
        if ($line -match '^\[(\S+ \S+?)\.\d+\].*\[Perf\] fps=(\S+) worst=(\S+) (.+)$') {
            $frames[$Matches[1]] = [pscustomobject]@{ Fps = [double]$Matches[2]; Worst = [double]$Matches[3]; Settings = $Matches[4].Trim() }
        }
    }
}
$joined = foreach ($row in $rows) {
    $frame = $frames[$row.Time]
    if ($frame) { $row | Select-Object *, @{ n = 'Fps'; e = { $frame.Fps } }, @{ n = 'Worst'; e = { $frame.Worst } }, @{ n = 'Test'; e = { "$($frame.Settings) hz=$($row.Hz)" } } }
}
if (-not $joined) { Write-Host 'No [Perf] lines matched. Raw data is in the CSV.'; exit }
$joined | Export-Csv ($csv -replace '\.csv$', '-joined.csv') -NoTypeInformation -Encoding UTF8
$joined | Group-Object Test | ForEach-Object {
    $g = $_.Group
    $avg = { param($n) [math]::Round(($g | Measure-Object $n -Average).Average, 1) }
    [pscustomobject]@{ Test = $_.Name; Sec = $_.Count; Fps = & $avg Fps; WorstMs = & $avg Worst; Gpu = & $avg GpuLoad; GpuMHz = & $avg GpuMHz; GpuW = & $avg GpuW; TopThread = & $avg TopThread; Cores = & $avg CpuCores }
} | Format-Table -AutoSize | Out-String -Width 200 | Tee-Object ($csv -replace '\.csv$', '-summary.txt')
