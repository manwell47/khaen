# build.ps1 - Khaen VST3 / Standalone build script for Windows
# Picks the newest installed Visual Studio that CMake can drive and builds through CMakePresets.json.
# Usage: .\build.ps1 [-Debug] [-Clean] [-Test] [-Preset vs2026|vs2022|ninja-msvc]

param(
    [switch]$Debug,
    [switch]$Clean,
    [switch]$Test,
    [ValidateSet("", "vs2026", "vs2022", "ninja-msvc")]
    [string]$Preset = ""
)

$buildType = if ($Debug) { "Debug" } else { "Release" }

# Newest first. Add a line here (and a preset in CMakePresets.json) for future versions.
$knownVisualStudios = @(
    @{ Preset = "vs2026"; Major = 18; Generator = "Visual Studio 18 2026" },
    @{ Preset = "vs2022"; Major = 17; Generator = "Visual Studio 17 2022" }
)

function Stop-Build([string]$message) {
    Write-Host "[X] $message" -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "[KHAEN] Multi-Format Synthesizer Build System" -ForegroundColor Cyan
Write-Host "===============================================" -ForegroundColor DarkGray

# -- Prerequisites --------------------------------------------------------------
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Stop-Build "CMake 3.22+ not found (https://cmake.org/download/)"
}
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    Stop-Build "Git not found (https://git-scm.com)"
}

# -- Select a preset ------------------------------------------------------------
if (-not $Preset) {
    $installedMajors = @()
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $installedMajors = @(& $vswhere -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationVersion | ForEach-Object { [int]($_ -split '\.')[0] })
    }

    $cmakeHelp = (& cmake --help) -join "`n"
    $installed = @($knownVisualStudios | Where-Object { $installedMajors -contains $_.Major })
    $usable    = @($installed | Where-Object { $cmakeHelp.Contains($_.Generator) })

    if ($installed.Count -eq 0) {
        Stop-Build "Visual Studio 2022 or 2026 with the 'Desktop development with C++' workload not found"
    }
    if ($usable.Count -eq 0) {
        Stop-Build "This CMake is too old for $($installed[0].Generator). Please update CMake (VS 2026 needs 4.2+)"
    }
    $Preset = $usable[0].Preset
}

$buildDir = Join-Path $PSScriptRoot "build\$Preset"

Write-Host "   Preset        : $Preset" -ForegroundColor Gray
Write-Host "   Target Config : $buildType" -ForegroundColor Gray
Write-Host "   Build folder  : $buildDir" -ForegroundColor Gray

# -- Clean if requested ---------------------------------------------------------
if ($Clean -and (Test-Path $buildDir)) {
    Write-Host "[CLEAN] Purging $buildDir ..." -ForegroundColor Yellow
    Remove-Item -Recurse -Force $buildDir
}

# Presets are resolved relative to the current directory
Push-Location $PSScriptRoot
try {
    Write-Host ""
    Write-Host "[CMAKE] Configuring..." -ForegroundColor Cyan
    & cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { Stop-Build "CMake configuration failed!" }

    Write-Host ""
    Write-Host "[BUILD] Compiling Khaen (VST3, Standalone, DSP tests)..." -ForegroundColor Cyan
    & cmake --build --preset "$Preset-$($buildType.ToLower())" --parallel
    if ($LASTEXITCODE -ne 0) { Stop-Build "Build failed! Check output above." }

    Write-Host ""
    Write-Host "[OK] BUILD COMPLETED SUCCESSFULLY!" -ForegroundColor Green
    $vst3Path       = Join-Path $buildDir "Khaen_artefacts\$buildType\VST3\Khaen.vst3"
    $standalonePath = Join-Path $buildDir "Khaen_artefacts\$buildType\Standalone\Khaen.exe"
    if (Test-Path $vst3Path) {
        Write-Host "   [VST3]       : $vst3Path" -ForegroundColor Cyan
        Write-Host "   [INSTALL]    : Copy to 'C:\Program Files\Common Files\VST3\'" -ForegroundColor Gray
    }
    if (Test-Path $standalonePath) {
        Write-Host "   [STANDALONE] : $standalonePath" -ForegroundColor Cyan
    }

    if ($Test) {
        Write-Host ""
        $testJobs = [Math]::Max(1, [Math]::Min(8, [Environment]::ProcessorCount - 2))
        Write-Host "[TEST] Running the test suite ($testJobs jobs)..." -ForegroundColor Cyan
        & ctest --test-dir $buildDir -C $buildType --output-on-failure --parallel $testJobs
        if ($LASTEXITCODE -ne 0) { Stop-Build "Tests failed!" }
        Write-Host "[OK] All tests passed." -ForegroundColor Green
    }
}
finally {
    Pop-Location
}
Write-Host ""
