param(
    [string]$BuildDir = "build"
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

# Prefer the local toolchain when present so ctest can also be used without a
# preconfigured PATH.
$qt = $env:QT_ROOT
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

& ctest --test-dir $BuildDir --output-on-failure
exit $LASTEXITCODE
