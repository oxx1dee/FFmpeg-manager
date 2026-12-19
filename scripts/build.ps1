param(
    [ValidateSet('Debug', 'Release')]
    [string]$Config = 'Release',
    [string]$Target = '',
    [switch]$NoTests,
    [switch]$ConfigureOnly
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$qtRoot = if ($env:QT_ROOT) { $env:QT_ROOT } else { 'C:\Qt\6.8.3\mingw_64' }
$mingwBin = if ($env:MINGW_BIN) { $env:MINGW_BIN } else { 'C:\Qt\Tools\mingw1310_64\bin' }
$cmake = if ($env:QT_CMAKE) { $env:QT_CMAKE } else { 'C:\Qt\Tools\CMake_64\bin\cmake.exe' }
$ninja = if ($env:QT_NINJA) { $env:QT_NINJA } else { 'C:\Qt\Tools\Ninja\ninja.exe' }

if (-not (Test-Path $cmake)) { throw "CMake not found: $cmake" }
if (-not (Test-Path $ninja)) { throw "Ninja not found: $ninja" }
if (-not (Test-Path (Join-Path $qtRoot 'bin\Qt6Core.dll'))) { throw "Qt not found: $qtRoot" }

$cmakeDir = Split-Path -Parent $cmake
$ninjaDir = Split-Path -Parent $ninja
$env:Path = "$qtRoot\bin;$mingwBin;$cmakeDir;$ninjaDir;" + $env:Path

# On machines where cmd.exe AutoRun breaks exit codes, a wrapper that calls `cmd /d` is used.
$cmdWrapper = Join-Path $root '.superpowers\tools\cmd_d.exe'
if (Test-Path $cmdWrapper) { $env:COMSPEC = $cmdWrapper }

$buildDir = Join-Path $root 'build'
$cache = Join-Path $buildDir 'CMakeCache.txt'

if (-not (Test-Path $cache)) {
    & $cmake -S $root -B $buildDir -G Ninja `
        "-DCMAKE_BUILD_TYPE=$Config" `
        "-DCMAKE_PREFIX_PATH=$qtRoot" `
        "-DCMAKE_MAKE_PROGRAM=$ninja" `
        "-DCMAKE_CXX_COMPILER=$mingwBin\g++.exe" `
        '-DBUILD_TESTING=ON'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ($ConfigureOnly) { exit 0 }

$buildArgs = @('--build', $buildDir, '--config', $Config)
if ($Target) { $buildArgs += @('--target', $Target) }
& $cmake @buildArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $NoTests) {
    & $cmake -E chdir $buildDir ctest --output-on-failure -C $Config
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
