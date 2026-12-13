param(
    [string]$QtRoot = $env:QT_ROOT,
    [string]$BuildDir = "build"
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

$qt = $QtRoot
if (-not $qt) {
    $local = Join-Path $repo ".tools/Qt/6.8.3/mingw_64"
    if (Test-Path $local) { $qt = $local }
}
if ($qt) {
    $qtBase = Split-Path (Split-Path $qt)
    $mingwBin = Join-Path $qtBase "Tools/mingw1310_64/bin"
    if (Test-Path (Join-Path $mingwBin "g++.exe")) {
        $env:Path = "$mingwBin;$(Join-Path $qt 'bin');$env:Path"
    }
}

$exe = Join-Path $repo "$BuildDir/bin/ProtocolStudio.exe"
if (-not (Test-Path $exe)) {
    throw "Executable not found: $exe. Run scripts/build.ps1 first."
}
& $exe
