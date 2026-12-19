param(
    [string]$PythonPath = '',
    [switch]$Package
)

$ErrorActionPreference = 'Stop'
function Invoke-Checked {
    param([string]$Executable, [string[]]$Arguments)
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Executable failed with exit code $LASTEXITCODE." }
}

Push-Location (Join-Path $PSScriptRoot '../..')
try {
    $venvPython = '.venv/Scripts/python.exe'
    if (-not (Test-Path -LiteralPath $venvPython)) {
        if ($PythonPath) {
            Invoke-Checked $PythonPath @('-m', 'venv', '.venv')
        } else {
            Invoke-Checked py @('-3.11', '-m', 'venv', '.venv')
        }
    }
    $python = (Resolve-Path -LiteralPath $venvPython).Path
    Invoke-Checked $python @('-c', 'import platform, struct, sys; sys.exit("CPython 3.11 x64 is required") if platform.python_implementation() != "CPython" or sys.version_info[:2] != (3, 11) or struct.calcsize("P") != 8 else None')
    Invoke-Checked $python @('-m', 'pip', 'install', 'pip==26.3.1')
    $requirements = @('-r', 'requirements.txt')
    if ($Package) { $requirements += @('-r', 'requirements-build.txt') }
    Invoke-Checked $python (@('-m', 'pip', 'install') + $requirements)
    Invoke-Checked $python @('engines/nuclear/prepare_nuclides.py')
    Invoke-Checked $python @('engines/particles/prepare_pdg.py')
    Invoke-Checked $python @('-m', 'pip', 'check')
} finally {
    Pop-Location
}
