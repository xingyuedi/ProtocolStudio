param(
    [string]$QtRoot = $env:QT_ROOT,
    [string]$BuildDir = "build",
    [string]$Configuration = "Debug",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

# Some Windows sandbox/toolchain combinations deny access to the user TEMP folder.
# Keep compiler/CMake scratch files inside the repository instead.
$localTemp = Join-Path $repo ".tmp"
New-Item -ItemType Directory -Force $localTemp | Out-Null
$env:TEMP = $localTemp
$env:TMP = $localTemp

function Find-Qt {
    param([string]$Candidate)
    if ($Candidate) {
        if (Test-Path (Join-Path $Candidate "lib/cmake/Qt6")) { return (Resolve-Path $Candidate).Path }
        throw "QtRoot '$Candidate' does not look like a Qt prefix (lib/cmake/Qt6 missing)."
    }
    $local = Join-Path $repo ".tools/Qt/6.8.3/mingw_64"
    if (Test-Path (Join-Path $local "lib/cmake/Qt6")) { return (Resolve-Path $local).Path }
    throw "Qt 6 not found. Pass -QtRoot or set QT_ROOT. See README.md."
}

$qt = Find-Qt $QtRoot
$qtBase = Split-Path (Split-Path $qt)   # .../Qt
$mingwBin = Join-Path $qtBase "Tools/mingw1310_64/bin"
$isWindows = [System.Environment]::OSVersion.Platform -eq [System.PlatformID]::Win32NT

if ($isWindows -and (Test-Path (Join-Path $mingwBin "g++.exe"))) {
    $env:Path = "$mingwBin;$(Join-Path $qt 'bin');$env:Path"
}

if ($Clean -and (Test-Path $BuildDir)) {
    $resolved = (Resolve-Path $BuildDir).Path
    $repoResolved = (Resolve-Path $repo).Path
    if (-not $resolved.StartsWith($repoResolved, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to delete a build directory outside the repository: $resolved"
    }
    Remove-Item -Recurse -Force $resolved
}

$configure = @(
    "-S", ".",
    "-B", $BuildDir,
    "-DCMAKE_BUILD_TYPE=$Configuration",
    "-DCMAKE_PREFIX_PATH=$qt"
)

if ($isWindows -and (Test-Path (Join-Path $mingwBin "g++.exe"))) {
    $configure += @(
        "-G", "MinGW Makefiles",
        "-DCMAKE_CXX_COMPILER=$(Join-Path $mingwBin 'g++.exe')",
        "-DCMAKE_MAKE_PROGRAM=$(Join-Path $mingwBin 'mingw32-make.exe')"
    )
}

Write-Host "Configuring with Qt at $qt"
& cmake @configure
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

Write-Host "Building..."
& cmake --build $BuildDir --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed." }

Write-Host "Running tests..."
& ctest --test-dir $BuildDir --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "Tests failed." }

Write-Host "Done. Executable: $(Join-Path $repo "$BuildDir/bin/ProtocolStudio.exe")"
