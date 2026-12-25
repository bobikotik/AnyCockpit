# Runs AnyCockpit inside a private SteamVR with no headset (null driver) and saves what each eye sees.
# Uses its own config folder through VR_CONFIG_PATH, so the real SteamVR settings are never touched.
#   powershell -ExecutionPolicy Bypass -File tools\headless_vr.ps1 -Out build\eyes.png
param([string]$Out = 'build\eyes.png', [string]$Exe = 'build\bin\AnyCockpit-cli.exe', [string]$ExtraArgs = '',
      [string]$SteamVr = 'C:\Steam\steamapps\common\SteamVR')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$work = Join-Path $root 'build\headless'
New-Item -ItemType Directory -Force "$work\config", "$work\logs" | Out-Null
if (Get-Process vrserver -ErrorAction SilentlyContinue) { throw 'SteamVR is already running; close it first.' }
$settings = @{
    steamvr = @{ forcedDriver = 'null'; activateMultipleDrivers = $false; enableHomeApp = $false; showMirrorView = $false }
    driver_null = @{ enable = $true; displayFrequency = 90; renderWidth = 1512; renderHeight = 1680; windowWidth = 1600; windowHeight = 900 }
    power = @{ pauseCompositorOnStandby = $false; turnOffScreensTimeout = 3600 }
}
[IO.File]::WriteAllText("$work\config\steamvr.vrsettings", ($settings | ConvertTo-Json))
$env:VR_CONFIG_PATH = "$work\config"
$env:VR_LOG_PATH = "$work\logs"
$started = Get-Date
Start-Process "$SteamVr\bin\win64\vrmonitor.exe"
try {
    $deadline = (Get-Date).AddSeconds(25)
    while (-not (Get-Process vrcompositor -ErrorAction SilentlyContinue)) {
        if ((Get-Date) -gt $deadline) { throw 'SteamVR did not start' }
        Start-Sleep -Milliseconds 300
    }
    Start-Sleep 3
    $p = Start-Process (Join-Path $root $Exe) -ArgumentList "--mirror `"$work\eye`" $ExtraArgs" -PassThru -WindowStyle Hidden
    $null = $p.Handle  # keeps ExitCode available
    if (-not $p.WaitForExit(20000)) { $p.Kill(); throw 'AnyCockpit-cli did not finish' }
    if ($p.ExitCode -ne 0) { throw "AnyCockpit-cli exit code $($p.ExitCode), see logs\cli.log" }
} finally {
    # Only the SteamVR processes this script started.
    Get-Process vrmonitor, vrserver, vrcompositor, vrdashboard, vrwebhelper -ErrorAction SilentlyContinue |
        Where-Object { $_.StartTime -ge $started } | Stop-Process -Force -ErrorAction SilentlyContinue
}
Add-Type -AssemblyName System.Drawing
$left = [Drawing.Image]::FromFile("$work\eye-left.bmp"); $right = [Drawing.Image]::FromFile("$work\eye-right.bmp")
$h = [int](800 * $left.Height / $left.Width)
$both = New-Object Drawing.Bitmap 1600, $h
$g = [Drawing.Graphics]::FromImage($both)
$g.DrawImage($left, 0, 0, 800, $h); $g.DrawImage($right, 800, 0, 800, $h)
$both.Save((Join-Path $root $Out))
$g.Dispose(); $both.Dispose(); $left.Dispose(); $right.Dispose()
"Saved $Out"
