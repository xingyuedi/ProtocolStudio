# Install the exact local toolchain used by the verification run.
# Requires Python 3.9+ and network access to download.qt.io.
param(
    [string]$QtVersion = "6.8.3"
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
$tools = Join-Path $repo ".tools"
New-Item -ItemType Directory -Force $tools | Out-Null
New-Item -ItemType Directory -Force (Join-Path $tools "pylib") | Out-Null

Write-Host "Installing aqtinstall into .tools/pylib ..."
python -m pip install --target (Join-Path $tools "pylib") aqtinstall --disable-pip-version-check
if ($LASTEXITCODE -ne 0) { throw "pip install failed." }

$env:PYTHONPATH = Join-Path $tools "pylib"
Write-Host "Installing Qt $QtVersion (win64_mingw + SerialPort) ..."
python -m aqt install-qt windows desktop $QtVersion win64_mingw -O (Join-Path $tools "Qt") --modules qtserialport
if ($LASTEXITCODE -ne 0) { throw "Qt download failed." }

Write-Host "Installing MinGW 13.1 ..."
python -m aqt install-tool windows desktop tools_mingw1310 -O (Join-Path $tools "Qt")
if ($LASTEXITCODE -ne 0) { throw "MinGW download failed." }

Write-Host "Toolchain ready under $tools/Qt"
