param(
    [string]$QtPrefix = $env:QTDIR,
    [string]$CMakePath = '',
    [string]$QtSources = '',
    [string]$OutputDirectory = '',
    [string]$BuildDirectory = '',
    [string]$PythonPath = ''
)

$ErrorActionPreference = 'Stop'
if (-not $QtPrefix) { throw 'Pass -QtPrefix pointing to the MSVC x64 Qt SDK, or set QTDIR.' }
if (-not $QtSources) { $QtSources = Join-Path (Split-Path $QtPrefix -Parent) 'Src' }
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (-not $PythonPath) { $PythonPath = Join-Path $projectRoot '.venv\Scripts\python.exe' }
$python = (Resolve-Path -LiteralPath $PythonPath -ErrorAction Stop).Path
$version = & $python (Join-Path $PSScriptRoot 'release_inventory.py') --version
if ($LASTEXITCODE -ne 0) { throw 'Could not read the candidate version.' }
if (-not $BuildDirectory) { $BuildDirectory = Join-Path $projectRoot 'build-release' }
$buildRoot = [IO.Path]::GetFullPath($BuildDirectory)
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $projectRoot "dist\ChemLab-$version-win-x64"
}
$outputPath = [IO.Path]::GetFullPath($OutputDirectory)
$workspacePath = [IO.Path]::GetFullPath($projectRoot).TrimEnd('\') + '\'
if (-not $outputPath.StartsWith($workspacePath, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'The output directory must be inside the project workspace.'
}
if (Test-Path -LiteralPath $outputPath) {
    throw "Output already exists: $outputPath. Choose a fresh -OutputDirectory."
}

if (-not $CMakePath) {
    $command = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($command) { $CMakePath = $command.Source }
    else {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        if (Test-Path $vswhere) {
            $CMakePath = & $vswhere -latest -products '*' -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' | Select-Object -First 1
        }
    }
}
if (-not $CMakePath) { throw 'CMake was not found. Pass -CMakePath.' }
$cmake = $CMakePath
$windeployqt = Join-Path $QtPrefix 'bin\windeployqt.exe'
foreach ($required in @($cmake, $python, $windeployqt)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required tool is missing: $required"
    }
}
& $python -c 'import PyInstaller, rdkit'
if ($LASTEXITCODE -ne 0) {
    throw 'Install the project build dependencies with .venv\Scripts\python.exe -m pip install -r requirements-build.txt.'
}

$cmakeBuild = Join-Path $buildRoot 'cmake'
$packageTag = Split-Path -Path $outputPath -Leaf
$pyDist = Join-Path $buildRoot "pyinstaller-$packageTag-dist"
$pyWork = Join-Path $buildRoot "pyinstaller-$packageTag-work"
$pySpec = Join-Path $buildRoot "pyinstaller-$packageTag-spec"
foreach ($freshPath in @($pyDist, $pyWork, $pySpec)) {
    if (Test-Path -LiteralPath $freshPath) {
        throw "Packaging work directory already exists: $freshPath"
    }
}
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null

Push-Location $projectRoot
$originalPath = $env:PATH
try {
    & $python (Join-Path $PSScriptRoot 'collect_licenses.py') --requirements (Join-Path $projectRoot 'requirements-build.txt') --check-only
    if ($LASTEXITCODE -ne 0) { throw 'Installed dependencies do not match the release pins.' }
    $sourceIdentity = & $python (Join-Path $PSScriptRoot 'release_inventory.py') $outputPath --source-hash-only
    if ($LASTEXITCODE -ne 0) { throw 'Could not fingerprint build inputs.' }
    & $cmake -S . -B $cmakeBuild -G 'Visual Studio 17 2022' -A x64 "-DQt6_DIR=$QtPrefix\lib\cmake\Qt6" "-DCHEMLAB_TEST_PYTHON:FILEPATH=$python"
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
    & $cmake --build $cmakeBuild --config Release -- /m:1
    if ($LASTEXITCODE -ne 0) { throw 'Release build failed.' }

    $releaseExe = Join-Path $cmakeBuild 'Release\ChemLab.exe'
    if (-not (Test-Path -LiteralPath $releaseExe -PathType Leaf)) {
        throw "Release executable is missing: $releaseExe"
    }
    New-Item -ItemType Directory -Path $outputPath -Force | Out-Null
    Copy-Item -LiteralPath $releaseExe -Destination $outputPath

    $env:PATH = "$(Join-Path $QtPrefix 'bin');$env:PATH"
    & $windeployqt --release --qmldir (Join-Path $projectRoot 'ui') --no-compiler-runtime --no-ffmpeg --dir $outputPath (Join-Path $outputPath 'ChemLab.exe')
    if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed.' }

    & $python -m PyInstaller --onedir --console --exclude-module tkinter --paths $projectRoot --name ChemLabWorker --distpath $pyDist --workpath $pyWork --specpath $pySpec (Join-Path $projectRoot 'engines\chemistry\worker.py')
    if ($LASTEXITCODE -ne 0) { throw 'PyInstaller failed.' }
    $workerFolder = Join-Path $pyDist 'ChemLabWorker'
    Copy-Item -LiteralPath $workerFolder -Destination (Join-Path $outputPath 'worker') -Recurse
    $qtVersion = (& $windeployqt --version | Select-Object -Last 1).Trim()
    & $python (Join-Path $PSScriptRoot 'collect_licenses.py') --requirements (Join-Path $projectRoot 'requirements-build.txt') --output (Join-Path $outputPath 'licenses') --qt-prefix $QtPrefix --qt-sources $QtSources --qt-version $qtVersion
    if ($LASTEXITCODE -ne 0) { throw 'Dependency notice collection failed.' }

    & $python (Join-Path $PSScriptRoot 'audit_payload.py') $outputPath --qt-prefix $QtPrefix
    if ($LASTEXITCODE -ne 0) { throw 'Payload inventory failed.' }

    $pythonAbi = & $python -c 'import sys; print(str(sys.version_info.major) + str(sys.version_info.minor))'
    if ($LASTEXITCODE -ne 0 -or $pythonAbi -notmatch '^\d{2,3}$') { throw 'Could not identify the Windows Python ABI.' }
    foreach ($requiredFile in @('ChemLab.exe', 'Qt6Core.dll', 'Qt6Quick.dll', 'platforms\qwindows.dll', 'worker\ChemLabWorker.exe', "worker\_internal\python$pythonAbi.dll")) {
        $filePath = Join-Path $outputPath $requiredFile
        if (-not (Test-Path -LiteralPath $filePath -PathType Leaf)) {
            throw "Package is incomplete, missing $requiredFile"
        }
    }
    $files = Get-ChildItem -LiteralPath $outputPath -File -Recurse
    if ($files.Name -contains 'nubase2020.txt') { throw 'The package must not contain the NUBASE table.' }
    $bytes = ($files | Measure-Object -Property Length -Sum).Sum
    $rdkitVersion = & $python -c 'import rdkit; print(rdkit.__version__)'
    $compilerRecord = Get-ChildItem -Path "$cmakeBuild/CMakeFiles/*/CMakeCXXCompiler.cmake" |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    $compilerText = Get-Content -Raw -LiteralPath $compilerRecord.FullName
    if ($compilerText -notmatch 'set\(CMAKE_CXX_COMPILER_VERSION "(19\.\d+\.\d+)(?:\.\d+)?"') {
        throw 'Could not identify the MSVC v14 compiler version.'
    }
    $compilerVersion = [version]$Matches[1]
    $qtBuildConfig = Get-Content -Raw -LiteralPath (Join-Path $QtPrefix 'mkspecs/qconfig.pri')
    $qtCompiler = foreach ($part in @('MAJOR', 'MINOR', 'PATCH')) {
        if ($qtBuildConfig -notmatch "QT_MSVC_${part}_VERSION\s*=\s*(\d+)") {throw 'Qt compiler metadata missing.'}
        $Matches[1]
    }
    $qtCompilerVersion = [version]($qtCompiler -join '.')
    if ($qtCompilerVersion.Major -ne 19) {throw 'Unsupported Qt compiler generation.'}
    $requiredCompiler = @($compilerVersion, $qtCompilerVersion) | Sort-Object -Descending | Select-Object -First 1
    $report = @(
        "ChemLab $version Windows x64 internal candidate"
        "Built: $(Get-Date -Format o)"
        "Build inputs SHA-256: $sourceIdentity"
        'Toolchain: Visual Studio 2022, MSVC x64'
        "Application compiler: $compilerVersion; Qt compiler: $qtCompilerVersion"
        "VC runtime minimum: 14.$($requiredCompiler.Minor).$($requiredCompiler.Build)"
        "Qt: $(& $windeployqt --version | Select-Object -Last 1)"
        "Python: $(& $python --version)"
        "RDKit: $rdkitVersion"
        'Qt: windeployqt --release --qmldir ui --no-compiler-runtime --no-ffmpeg'
        'Worker: PyInstaller --onedir --exclude-module tkinter, packaged under worker/'
        "Payload before build report, source fingerprint and CycloneDX inventory: $($files.Count) files, $bytes bytes"
        'Clean Windows machine validation: pending'
        'VC++ runtime: install the official Microsoft Visual C++ Redistributable if absent'
    )
    $report | Set-Content -LiteralPath (Join-Path $outputPath 'BUILD-REPORT.txt') -Encoding UTF8
    $finalIdentity = & $python (Join-Path $PSScriptRoot 'release_inventory.py') $outputPath --snapshot-dir (Join-Path $buildRoot 'source-snapshots')
    if ($LASTEXITCODE -ne 0 -or $finalIdentity -ne $sourceIdentity) { throw 'Final inventory failed or source changed since configure.' }
    Write-Host "PACKAGE=$outputPath"
    Write-Host "FILES=$($files.Count)"
    Write-Host "BYTES=$bytes"
} finally {
    $env:PATH = $originalPath
    Pop-Location
}
