# Packs a release for players: build\package\AnyCockpit-<version>.zip. Run build.bat first.
# Templates, models and the script are taken from the last commit. The player's own profiles\ stays out: AnyCockpit fills it from
# templates\ at the first start, so unpacking a new version over an old one keeps the profiles.
# examples\ (ready profiles for games) is only in the repository.
#   powershell -ExecutionPolicy Bypass -File tools\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$bin = Join-Path $root 'build\bin'
$version = (Select-String -Path "$root\CMakeLists.txt" -Pattern 'project\(AnyCockpit VERSION ([\d.]+)').Matches[0].Groups[1].Value
$built = (Get-Item "$bin\AnyCockpit.exe").VersionInfo.FileVersion
if ($built -ne $version) { throw "build\bin\AnyCockpit.exe is version $built, not $version. Run build.bat." }
$name = "AnyCockpit-$version"
$release = Join-Path $root 'build\package'  # not "release": to Windows that is build\Release, where the libraries are
$out = Join-Path $release $name
if (Test-Path $release) { Remove-Item -Recurse -Force $release }
New-Item -ItemType Directory $out | Out-Null

$files = Join-Path $release 'files.zip'
git -C $root archive --format=zip -o $files HEAD assets templates README.md README.ru.md LICENSE docs tools/setup_vjoy.ps1
if ($LASTEXITCODE) { throw 'git archive failed' }
Expand-Archive $files $out
Remove-Item $files
Copy-Item "$bin\AnyCockpit.exe", "$bin\AnyCockpit-cli.exe", "$bin\openvr_api.dll" $out
New-Item -ItemType Directory "$out\licenses" | Out-Null
foreach ($library in Get-ChildItem "$root\third_party" -Directory) {
    Copy-Item (Get-ChildItem $library.FullName -Filter 'LICENSE*')[0].FullName "$out\licenses\$($library.Name).txt"
}
foreach ($needed in 'assets\controls', 'assets\input\actions.json', 'templates\hotas.json', 'LICENSE', 'assets\lang\ru.json', 'README.ru.md', 'tools\setup_vjoy.ps1', 'README.md', 'docs\MANUAL.md', 'docs\MANUAL.ru.md', 'docs\window.png') {
    if (-not (Test-Path "$out\$needed")) { throw "$needed is missing" }
}
# To read the crash dumps of this very build with. Not for players: keep it.
Compress-Archive "$bin\AnyCockpit.pdb", "$bin\AnyCockpit-cli.pdb", "$bin\AnyCockpit.exe", "$bin\AnyCockpit-cli.exe" "$release\$name-symbols.zip"
# Not Compress-Archive: it writes paths with backslashes, which some programs unpack wrongly.
& "$env:SystemRoot\System32\tar.exe" -a -c -f "$release\$name.zip" -C $release $name
if ($LASTEXITCODE) { throw 'tar failed' }
Get-Item "$release\$name.zip" | Select-Object FullName, Length | Format-List
