# Builds the Release package: Qt deployment, portable ZIP and Inno Setup installer.
param(
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = '0.4.0'
$packageName = "FFmpegManager-$version-win64"
$qtRoot = if ($env:QT_ROOT) { $env:QT_ROOT } else { 'C:\Qt\6.8.3\mingw_64' }
$mingwBin = if ($env:MINGW_BIN) { $env:MINGW_BIN } else { 'C:\Qt\Tools\mingw1310_64\bin' }

if (-not (Test-Path (Join-Path $qtRoot 'bin\windeployqt.exe'))) {
    throw "windeployqt not found under $qtRoot\bin"
}

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$builtExe = Join-Path $root 'build\ffmpeg-manager.exe'
if (-not (Test-Path $builtExe)) { throw "Built executable not found: $builtExe" }

$distDir = Join-Path $root 'dist'
$versionDir = Join-Path $distDir $version
$stageDir = Join-Path $versionDir $packageName
New-Item -ItemType Directory -Force -Path $versionDir | Out-Null
if (Test-Path $stageDir) { Remove-Item -LiteralPath $stageDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

$stagedExe = Join-Path $stageDir 'ffmpeg-manager.exe'
Copy-Item -LiteralPath $builtExe -Destination $stagedExe

$env:Path = "$qtRoot\bin;$mingwBin;" + $env:Path
$windeployqt = Join-Path $qtRoot 'bin\windeployqt.exe'
& $windeployqt --release --compiler-runtime --no-translations --no-opengl-sw --no-system-d3d-compiler $stagedExe
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }

foreach ($dll in @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')) {
    $sourceDll = Join-Path $mingwBin $dll
    if (-not (Test-Path $sourceDll)) { throw "MinGW runtime DLL not found: $sourceDll" }
    Copy-Item -LiteralPath $sourceDll -Destination (Join-Path $stageDir $dll) -Force
}

foreach ($required in @('Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'Qt6Network.dll', 'platforms\qwindows.dll')) {
    if (-not (Test-Path (Join-Path $stageDir $required))) {
        throw "Deployment is missing required file: $required"
    }
}

Copy-Item -LiteralPath (Join-Path $root 'packaging\README.txt') -Destination (Join-Path $stageDir 'README.txt') -Force

$zipPath = Join-Path $versionDir "$packageName-portable.zip"
if (Test-Path $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
Compress-Archive -Path $stageDir -DestinationPath $zipPath -CompressionLevel Optimal

$isccCandidates = @(
    $env:ISCC,
    (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
    'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
    'C:\Program Files\Inno Setup 6\ISCC.exe'
) | Where-Object { $_ -and (Test-Path $_) }
$iscc = $isccCandidates | Select-Object -First 1
if (-not $iscc) {
    throw 'Inno Setup 6 (ISCC.exe) not found. Install it with: winget install --id JRSoftware.InnoSetup -e'
}

$setupPath = Join-Path $versionDir "$packageName-setup.exe"
if (Test-Path $setupPath) { Remove-Item -LiteralPath $setupPath -Force }
& $iscc (Join-Path $root 'packaging\installer.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }
if (-not (Test-Path $setupPath)) { throw "Installer was not created: $setupPath" }

Get-Item -LiteralPath $zipPath, $setupPath | ForEach-Object {
    '{0} ({1:N1} MB)' -f $_.FullName, ($_.Length / 1MB)
}
