# Configures vJoy devices 1 and 2: 8 axes and 128 buttons each. Asks for administrator rights.
# Replaces the present configuration of these two devices; the other devices are not touched.
#   powershell -ExecutionPolicy Bypass -File tools\setup_vjoy.ps1
param([switch]$FromApp)  # started by its window, which has let go of the devices; shows the result until a key is pressed
$ErrorActionPreference = 'Stop'
try {
    $config = Join-Path $env:ProgramFiles 'vJoy\x64\vJoyConfig.exe'
    if (-not (Test-Path $config)) { throw 'vJoy is not installed: https://github.com/BrunnerInnovation/vJoy/releases' }
    if (-not $FromApp -and (Get-Process AnyCockpit, AnyCockpit-cli -ErrorAction SilentlyContinue)) { throw 'Close AnyCockpit first.' }
    foreach ($id in 1, 2) {
        $p = Start-Process $config -ArgumentList "$id -f -a x y z rx ry rz sl0 sl1 -b 128" -Verb RunAs -Wait -PassThru
        "Device ${id}: exit code $($p.ExitCode)"
    }
    & $config -t 1 2
} catch {
    if (-not $FromApp) { throw }
    Write-Host $_ -ForegroundColor Red
}
if ($FromApp) { Read-Host 'Press Enter' }
