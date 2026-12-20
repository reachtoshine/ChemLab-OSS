#requires -Version 7.4
param(
    [Parameter(Mandatory)][string]$Sources,
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$InstallDirectory,
    [int]$Jobs = 8
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$sourcesPath = (Resolve-Path -LiteralPath $Sources).Path
$buildPath = [IO.Path]::GetFullPath($BuildDirectory)
$installPath = [IO.Path]::GetFullPath($InstallDirectory)
if ((Test-Path -LiteralPath $buildPath) -or (Test-Path -LiteralPath $installPath)) {
    throw 'Use fresh Qt build and installation directories.'
}
foreach ($tool in @('cl.exe', 'cmake.exe', 'ninja.exe', 'python.exe')) {
    Get-Command $tool -ErrorAction Stop | Out-Null
}
$python = (Get-Command python.exe -ErrorAction Stop).Source
& $python -c 'import spdx_tools.spdx.clitools.pyspdxtools'
New-Item -ItemType Directory -Path $buildPath | Out-Null
Push-Location $buildPath
try {
    & (Join-Path $sourcesPath 'configure.bat') -opensource -confirm-license -release -shared `
        -nomake tests -nomake examples -submodules qtbase,qtdeclarative,qtshadertools,qtsvg,qtquicktimeline,qtquick3d,qtimageformats,qttools,qttranslations `
        -prefix $installPath -- -DQT_GENERATE_SBOM=ON -DQT_SBOM_REQUIRE_GENERATE_SPDX_V2_JSON=ON "-DQT_SBOM_PYTHON_INTERP=$python"
    cmake --build $buildPath --parallel $Jobs
    cmake --install $buildPath
    foreach ($relative in @('bin/windeployqt.exe', 'lib/cmake/Qt6Quick3D/Qt6Quick3DConfig.cmake', 'sbom/qtbase-6.12.1.spdx.json')) {
        if (-not (Test-Path -LiteralPath (Join-Path $installPath $relative) -PathType Leaf)) {
            throw "Qt SDK is incomplete: $relative"
        }
    }
} finally {
    Pop-Location
}
