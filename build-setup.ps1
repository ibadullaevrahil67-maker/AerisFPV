param(
    [Parameter(Mandatory)][string]$ReleaseDirectory,
    [string]$BuildDirectory = 'build\setup'
)
$ErrorActionPreference = 'Stop'
$release = (Resolve-Path -LiteralPath $ReleaseDirectory).Path
$build = Join-Path $PSScriptRoot $BuildDirectory
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 C++ required' }
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
& $cmake -S (Join-Path $PSScriptRoot 'installer') -B $build -G 'Visual Studio 17 2022' -A x64 -T v143 -D "AERIS_RELEASE_DIRECTORY=$release" -D CMAKE_SYSTEM_VERSION=10.0.26100.0
if ($LASTEXITCODE) { throw 'Setup configure failed' }
& $cmake --build $build --config Release --parallel
if ($LASTEXITCODE) { throw 'Setup build failed' }
& $ctest --test-dir $build -C Release --output-on-failure
if ($LASTEXITCODE) { throw 'Setup regression failed' }
Write-Output (Join-Path $build 'Release\AerisFPV-Setup.exe')
