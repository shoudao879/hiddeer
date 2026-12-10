$ErrorActionPreference = "Stop"

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = $null
$cmake = $null

$knownVcVars = @(
    "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
)
foreach ($p in $knownVcVars) {
    if (Test-Path -LiteralPath $p) { $vcvars = $p; break }
}
if (-not $vcvars -and (Test-Path -LiteralPath $vswhere)) {
    $vsRoot = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsRoot) {
        $cand = Join-Path $vsRoot "VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path -LiteralPath $cand) { $vcvars = $cand }
    }
}
if (-not $vcvars) {
    throw "Visual Studio 2022 C++ Build Tools (vcvars64.bat) not found."
}

$vsBase = Split-Path (Split-Path (Split-Path (Split-Path $vcvars)))
$cmakeCand = Join-Path $vsBase "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (Test-Path -LiteralPath $cmakeCand) {
    $cmake = $cmakeCand
} else {
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { $cmake = $cmd.Source }
}
if (-not $cmake) {
    throw "cmake.exe not found."
}

$root = $PSScriptRoot
$buildDir = Join-Path $root "build"
$distDir = Join-Path $root "dist"

$tempBat = Join-Path $env:TEMP ("hiddeer_build_" + [guid]::NewGuid().ToString("N") + ".cmd")
$batContent = @(
    "@echo off"
    "call `"$vcvars`" >nul"
    "if errorlevel 1 exit /b 1"
    "`"$cmake`" -S `"$root`" -B `"$buildDir`" -G `"NMake Makefiles`" -DCMAKE_BUILD_TYPE=Release"
    "if errorlevel 1 exit /b 1"
    "`"$cmake`" --build `"$buildDir`""
    "if errorlevel 1 exit /b 1"
    "`"$buildDir\hiddeer_tests.exe`""
    "if errorlevel 1 exit /b 1"
) -join "`r`n"

try {
    [System.IO.File]::WriteAllText($tempBat, $batContent, [System.Text.Encoding]::ASCII)
    & cmd.exe /d /c $tempBat
    if ($LASTEXITCODE -ne 0) {
        throw "Build or tests failed with exit code $LASTEXITCODE"
    }
} finally {
    if (Test-Path -LiteralPath $tempBat) {
        Remove-Item -LiteralPath $tempBat -Force -ErrorAction SilentlyContinue
    }
}

New-Item -ItemType Directory -Path $distDir -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $buildDir "Hiddeer.exe") -Destination (Join-Path $distDir "Hiddeer.exe") -Force
Write-Host "Build succeeded: $(Join-Path $distDir 'Hiddeer.exe')"
