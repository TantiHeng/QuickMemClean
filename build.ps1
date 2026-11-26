param(
    [string]$ZigExe = "",
    [string]$ToolchainBin = "",
    [string]$OutExe = (Join-Path $PSScriptRoot "dist\QuickMemClean.exe"),
    [switch]$RunTests
)

$ErrorActionPreference = 'Stop'

$srcDir = Join-Path $PSScriptRoot "src"
$testDir = Join-Path $PSScriptRoot "tests"
$buildDir = Join-Path $PSScriptRoot "build"
$outDir = Split-Path -Parent $OutExe

New-Item -ItemType Directory -Force -Path $buildDir, $outDir | Out-Null

$prodSources = @(
    (Join-Path $srcDir "main.cpp"),
    (Join-Path $srcDir "memory_cleaner.cpp"),
    (Join-Path $srcDir "win32_backend.cpp")
)

if ($ZigExe) {
    $resFile = Join-Path $buildDir "app.res"
    & $ZigExe rc "/I$srcDir" "/fo$resFile" (Join-Path $srcDir "app.rc")
    if ($LASTEXITCODE -ne 0) { throw "zig rc failed" }

    $prodFlags = @(
        "c++",
        "-target", "x86_64-windows-gnu",
        "-std=c++17",
        "-Os",
        "-Wall", "-Wextra", "-Wpedantic", "-Werror",
        "-fno-exceptions", "-fno-rtti",
        "-ffunction-sections", "-fdata-sections",
        "-municode",
        "-Wl,--subsystem,windows",
        "-s",
        "-Wl,--gc-sections",
        "-Wl,--nxcompat",
        "-Wl,--dynamicbase",
        "-Wl,--high-entropy-va"
    )

    & $ZigExe @prodFlags @prodSources $resFile -lkernel32 -ladvapi32 -o $OutExe
    if ($LASTEXITCODE -ne 0) { throw "production build via zig c++ failed" }
} else {
    $gpp = if ($ToolchainBin) { Join-Path $ToolchainBin "g++.exe" } else { (Get-Command g++).Source }
    $windres = if ($ToolchainBin) { Join-Path $ToolchainBin "windres.exe" } else { (Get-Command windres).Source }

    $resObj = Join-Path $buildDir "app.res.o"
    & $windres -I $srcDir -i (Join-Path $srcDir "app.rc") -o $resObj -O coff
    if ($LASTEXITCODE -ne 0) { throw "windres failed" }

    $prodFlags = @(
        "-std=c++17",
        "-Os",
        "-Wall", "-Wextra", "-Wpedantic", "-Werror",
        "-fno-exceptions", "-fno-rtti",
        "-ffunction-sections", "-fdata-sections",
        "-municode",
        "-Wl,--subsystem,windows",
        "-s",
        "-Wl,--gc-sections",
        "-Wl,--nxcompat",
        "-Wl,--dynamicbase",
        "-Wl,--high-entropy-va",
        "-static-libgcc",
        "-static-libstdc++"
    )

    & $gpp @prodFlags @prodSources $resObj -lkernel32 -ladvapi32 -o $OutExe
    if ($LASTEXITCODE -ne 0) { throw "production build via g++ failed" }
}

Write-Output ("Built: {0} ({1} bytes)" -f $OutExe, (Get-Item $OutExe).Length)

if ($RunTests) {
    $testExe = Join-Path $buildDir "test_memory_cleaner.exe"
    if ($ZigExe) {
        $testFlags = @(
            "c++",
            "-target", "x86_64-windows-gnu",
            "-std=c++17",
            "-O2",
            "-Wall", "-Wextra", "-Wpedantic", "-Werror",
            "-I$srcDir"
        )
        & $ZigExe @testFlags (Join-Path $testDir "test_memory_cleaner.cpp") (Join-Path $srcDir "memory_cleaner.cpp") -o $testExe
    } else {
        $gpp = if ($ToolchainBin) { Join-Path $ToolchainBin "g++.exe" } else { (Get-Command g++).Source }
        $testFlags = @(
            "-std=c++17",
            "-O2",
            "-Wall", "-Wextra", "-Wpedantic", "-Werror",
            "-I$srcDir",
            "-static-libgcc",
            "-static-libstdc++"
        )
        & $gpp @testFlags (Join-Path $testDir "test_memory_cleaner.cpp") (Join-Path $srcDir "memory_cleaner.cpp") -o $testExe
    }
    if ($LASTEXITCODE -ne 0) { throw "test build failed" }

    & $testExe
    if ($LASTEXITCODE -ne 0) { throw "unit tests failed" }
}
