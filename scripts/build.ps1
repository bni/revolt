#Requires -RunAsAdministrator
<#
.SYNOPSIS
    Builds Revolt on Windows 11 x64 from a clean machine.

.DESCRIPTION
    This single script checks for the required toolchain, bootstraps the
    third-party dependencies and produces a runnable revolt.exe.

    Prerequisites the script does NOT install for you (it checks and fails
    with instructions if they are missing):

      * Build Tools for Visual Studio 2022, with the
        "Desktop development with C++" workload (MSVC + Windows SDK +
        "C++ CMake tools for Windows"). The Visual Studio IDE is NOT needed.
      * Git for Windows.

    Everything else is handled here:
      * vcpkg is downloaded and bootstrapped with Git.
      * SDL3, SDL3_image and SDL3_mixer are installed with vcpkg.
      * CLI11, utfcpp, CRC++ and libADLMIDI are downloaded by CMake FetchContent.
      * CMake is configured with Ninja and the project is built.

    The original Syndicate data files are NOT required to build and are not
    bundled by default: Revolt auto-detects a GOG install at runtime. Pass
    -DeployOriginalData to copy the selected data set next to the executable;
    use -OriginalData to select data_floppy, data_plus, data_revolt or an
    absolute path instead of the data_plus default (the same default as
    scripts/build.sh).

.PARAMETER BuildType
    CMake build type. Defaults to Release.

.PARAMETER OriginalData
    Which original Syndicate data set to stage: data_floppy, data_plus,
    data_revolt, or an absolute path. Defaults to the FS_ORIGINAL_DATA
    environment variable, or data_plus when that is not set - the same
    default as scripts/build.sh on macOS and Linux. Only used when
    -DeployOriginalData is given.

.PARAMETER DeployOriginalData
    Bundle the selected original Syndicate data set with the build, copying
    it next to the executable (<build>\game\data). Off by default, matching
    CMake's FS_DEPLOY_ORIGINAL_DATA option: without it the data is supplied
    by the user at runtime. Setting the FS_DEPLOY_ORIGINAL_DATA environment
    variable to 1/on/true/yes enables it as well.

.PARAMETER BuildDir
    Build directory, relative to the repository root (or an absolute path).
    Defaults to build.

.PARAMETER Clean
    Delete the build directory before configuring.

.EXAMPLE
    .\scripts\build.ps1

.EXAMPLE
    .\scripts\build.ps1 -Clean -BuildType RelWithDebInfo

.EXAMPLE
    .\scripts\build.ps1 -OriginalData data_revolt

.EXAMPLE
    .\scripts\build.ps1 -DeployOriginalData -OriginalData data_revolt

    ------------------------------------------------------------------
    QUICK START - build from a local clone
    ------------------------------------------------------------------
    Clone the repository onto local disk (much faster than copying it over
    the shared folder). Do not build from a network/UNC path: cmd.exe
    rejects a UNC working directory and Git cannot clone onto one. In an
    ELEVATED PowerShell:

    cd C:\Users\bni\Downloads
    git clone https://github.com/bni/revolt.git revolt
    cd revolt
    Set-ExecutionPolicy -Scope Process Bypass -Force
    .\scripts\build.ps1 -Clean

    (Delete C:\Users\bni\Downloads\revolt first if it already exists.)
    data_plus/data_revolt are gitignored, so the clone has no original data:
    the game still auto-detects a GOG install, or pass -DeployOriginalData
    -OriginalData <path> to bundle one.
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')]
    [string]$BuildType = 'Release',

    [string]$OriginalData,

    [switch]$DeployOriginalData,

    [string]$BuildDir = 'build',

    [switch]$Clean
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# Constants
# ---------------------------------------------------------------------------
$BuildToolsPage = 'https://visualstudio.microsoft.com/downloads/'
$BuildToolsExe  = 'https://aka.ms/vs/17/release/vs_BuildTools.exe'
$GitDownload    = 'https://git-scm.com/download/win'
$CMakeDownload  = 'https://cmake.org/download/'

# ---------------------------------------------------------------------------
# Small helpers
# ---------------------------------------------------------------------------
function Write-Step([string]$Text) {
    Write-Host ''
    Write-Host "==> $Text" -ForegroundColor Cyan
}

function Write-Ok([string]$Text) {
    Write-Host "    $Text" -ForegroundColor DarkGray
}

function Fail([string]$Message) {
    Write-Host ''
    Write-Host '  =================================================================' -ForegroundColor Red
    Write-Host '   BUILD SETUP FAILED' -ForegroundColor Red
    Write-Host '  =================================================================' -ForegroundColor Red
    Write-Host ''
    Write-Host $Message
    Write-Host ''
    exit 1
}

function Assert-ExitCode([string]$What) {
    if ($LASTEXITCODE -ne 0) {
        Fail "$What failed with exit code $LASTEXITCODE."
    }
}

# ---------------------------------------------------------------------------
# Locate the repository. This script lives in <repo>/scripts/, so the
# repository root is the parent directory of the script folder.
# ---------------------------------------------------------------------------
if ($PSScriptRoot) {
    $root = Split-Path -Parent $PSScriptRoot
} else {
    $root = (Get-Location).Path
}

Write-Host ''
Write-Host '  Revolt - Windows build' -ForegroundColor Green
Write-Host "  Repository: $root"

if (-not (Test-Path -LiteralPath (Join-Path $root 'CMakeLists.txt'))) {
    Fail @"
Could not find CMakeLists.txt in the parent of the script folder.

build.ps1 must live in the <repository>\scripts\ folder of the Revolt
repository, so that its parent contains CMakeLists.txt.
"@
}

# ---------------------------------------------------------------------------
# Configuration (mirrors scripts/build.sh; override through the environment)
# ---------------------------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($OriginalData)) {
    $envOriginalData = [Environment]::GetEnvironmentVariable('FS_ORIGINAL_DATA')
    if ([string]::IsNullOrWhiteSpace($envOriginalData)) {
        $OriginalData = 'data_plus'
    } else {
        $OriginalData = $envOriginalData
    }
}

# The original data is only bundled when explicitly requested, mirroring CMake's
# FS_DEPLOY_ORIGINAL_DATA option (default OFF). It can also be enabled through
# the environment, like FS_ORIGINAL_DATA above.
if (-not $DeployOriginalData) {
    $envDeployOriginalData = [Environment]::GetEnvironmentVariable('FS_DEPLOY_ORIGINAL_DATA')
    if ($envDeployOriginalData -and ($envDeployOriginalData.Trim().ToLowerInvariant() -in @('1', 'on', 'true', 'yes'))) {
        $DeployOriginalData = $true
    }
}

if ([System.IO.Path]::IsPathRooted($OriginalData)) {
    $OriginalDataPath = $OriginalData
} else {
    $OriginalDataPath = Join-Path $root $OriginalData
}
if ($DeployOriginalData -and -not (Test-Path -LiteralPath $OriginalDataPath)) {
    Write-Host "    warning: original data '$OriginalData' not found at '$OriginalDataPath';" -ForegroundColor Yellow
    Write-Host '             CMake will warn and build without bundled original data.' -ForegroundColor Yellow
}

if ([System.IO.Path]::IsPathRooted($BuildDir)) {
    $buildDir = $BuildDir
} else {
    $buildDir = Join-Path $root $BuildDir
}

Write-Host "  Build dir : $buildDir"
Write-Host "  Data set  : $OriginalData (deploy: $DeployOriginalData)"

# ---------------------------------------------------------------------------
# 1. Git for Windows
# ---------------------------------------------------------------------------
Write-Step 'Checking for Git for Windows'

$git = Get-Command git.exe -ErrorAction SilentlyContinue
if (-not $git) {
    Fail @"
Git for Windows was not found on the PATH.

Both the CMake FetchContent step and the vcpkg bootstrap need Git.

Install it from:
  $GitDownload

Keep the default option "Git from the command line and also from
3rd-party software" so that 'git' ends up on the PATH, then re-open
an Administrator PowerShell and run this script again.
"@
}
Write-Ok "Found $($git.Source)"

# ---------------------------------------------------------------------------
# 2. Visual Studio Build Tools
# ---------------------------------------------------------------------------
Write-Step 'Checking for Visual Studio Build Tools'

$programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
$vswhere = Join-Path $programFilesX86 'Microsoft Visual Studio\Installer\vswhere.exe'

if (-not (Test-Path -LiteralPath $vswhere)) {
    Fail @"
Visual Studio Build Tools were not found on this machine.

This script needs "Build Tools for Visual Studio 2022" with the
"Desktop development with C++" workload. The Visual Studio IDE is
NOT required.

  1. Download the Build Tools installer:
       $BuildToolsPage
       (direct download: $BuildToolsExe)

  2. In the installer, on the "Workloads" tab, check:
       [x] Desktop development with C++

  3. In the "Installation details" pane on the right, make sure these
     components are checked:
       [x] MSVC v143 - VS 2022 C++ x64/x86 build tools (Latest)
       [x] Windows 11 SDK
       [x] C++ CMake tools for Windows

  4. Install, then re-open an Administrator PowerShell and run this
     script again.
"@
}

$vsPath = & $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath | Select-Object -First 1

if ([string]::IsNullOrWhiteSpace($vsPath)) {
    Fail @"
Visual Studio Build Tools are installed, but the MSVC C++ toolset
("MSVC v143 - VS 2022 C++ x64/x86 build tools") is missing.

Open "Visual Studio Installer" -> Modify -> "Desktop development with C++"
and check, under "Installation details":
  [x] MSVC v143 - VS 2022 C++ x64/x86 build tools (Latest)

Then re-run this script.
"@
}
Write-Ok "Found Build Tools at $vsPath"

# ---------------------------------------------------------------------------
# 3. CMake and Ninja (shipped with "C++ CMake tools for Windows")
# ---------------------------------------------------------------------------
Write-Step 'Checking for CMake and Ninja'

$cmake = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ninja = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'

if (-not (Test-Path -LiteralPath $cmake)) {
    $onPath = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($onPath) { $cmake = $onPath.Source }
}
if (-not (Test-Path -LiteralPath $ninja)) {
    $onPath = Get-Command ninja.exe -ErrorAction SilentlyContinue
    if ($onPath) { $ninja = $onPath.Source }
}

$missingTools = @()
if (-not (Test-Path -LiteralPath $cmake)) { $missingTools += 'CMake' }
if (-not (Test-Path -LiteralPath $ninja)) { $missingTools += 'Ninja' }

if ($missingTools.Count -gt 0) {
    Fail @"
Missing build tool(s): $($missingTools -join ', ').

These ship with the "C++ CMake tools for Windows" component of the
Visual Studio Build Tools, which does not appear to be installed.

Open "Visual Studio Installer" -> Modify -> "Desktop development with C++"
and check:
  [x] C++ CMake tools for Windows

Alternatively install a standalone CMake >= 3.28 from:
  $CMakeDownload
and put it (and Ninja) on the PATH.

Then re-run this script.
"@
}
Write-Ok "CMake: $cmake"
Write-Ok "Ninja: $ninja"

# Require CMake >= 3.28 (declared by the project).
$cmakeVersionLine = & $cmake --version | Select-Object -First 1
$cmakeVersion = $null
if ($cmakeVersionLine -match '(\d+)\.(\d+)\.(\d+)') {
    $cmakeVersion = [version]"$($Matches[1]).$($Matches[2]).$($Matches[3])"
}
if (-not $cmakeVersion -or $cmakeVersion -lt [version]'3.28') {
    Fail @"
CMake is too old: found "$cmakeVersionLine", but Revolt requires 3.28 or newer.

Update "Build Tools for Visual Studio 2022" to the latest release via the
Visual Studio Installer, or install a standalone CMake >= 3.28 from:
  $CMakeDownload
and make sure it is on the PATH.
"@
}
Write-Ok "CMake version $cmakeVersion (>= 3.28)"

# ---------------------------------------------------------------------------
# 4. Enter the MSVC x64 environment
# ---------------------------------------------------------------------------
Write-Step 'Setting up the MSVC x64 build environment'

$devShellModule = Join-Path $vsPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll'
if (Test-Path -LiteralPath $devShellModule) {
    Import-Module $devShellModule
    Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation `
        -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
}

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    # Fallback: parse the environment exported by vcvarsall.bat.
    $vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvarsall.bat'
    if (-not (Test-Path -LiteralPath $vcvars)) {
        Fail "Could not set up the MSVC environment: vcvarsall.bat not found under '$vsPath'."
    }
    $envDump = & cmd.exe /c "`"$vcvars`" x64 >nul 2>&1 && set"
    if ($null -ne $envDump) {
        foreach ($line in $envDump) {
            $eq = $line.IndexOf('=')
            if ($eq -gt 0) {
                Set-Item -Path ("env:" + $line.Substring(0, $eq)) -Value $line.Substring($eq + 1)
            }
        }
    }
}

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    Fail @"
The MSVC compiler (cl.exe) is still not available after setting up the
build environment.

Make sure "MSVC v143 - VS 2022 C++ x64/x86 build tools (Latest)" is
installed in the Visual Studio Installer, then re-run this script.
"@
}
Write-Ok "MSVC x64 environment ready"

# ---------------------------------------------------------------------------
# 5. vcpkg bootstrap
# ---------------------------------------------------------------------------
Write-Step 'Preparing vcpkg'

$vcpkgRoot = $null
if ($env:VCPKG_ROOT -and
    (Test-Path -LiteralPath (Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'))) {
    $vcpkgRoot = $env:VCPKG_ROOT
    Write-Ok "Using VCPKG_ROOT: $vcpkgRoot"
}

if (-not $vcpkgRoot) {
    $bundled = Join-Path $vsPath 'VC\vcpkg'
    if (Test-Path -LiteralPath (Join-Path $bundled 'scripts\buildsystems\vcpkg.cmake')) {
        $vcpkgRoot = $bundled
        Write-Ok "Using the vcpkg bundled with Visual Studio: $vcpkgRoot"
    }
}

if (-not $vcpkgRoot) {
    $vcpkgRoot = Join-Path $env:LOCALAPPDATA 'revolt\vcpkg'
    Write-Ok "Using a private vcpkg clone at: $vcpkgRoot"
}

$vcpkgExe = Join-Path $vcpkgRoot 'vcpkg.exe'
if (-not (Test-Path -LiteralPath $vcpkgExe)) {
    if (-not (Test-Path -LiteralPath (Join-Path $vcpkgRoot '.vcpkg-root'))) {
        Write-Host "    Cloning vcpkg (shallow) ..." -ForegroundColor DarkGray
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $vcpkgRoot) | Out-Null
        & git clone --depth 1 https://github.com/microsoft/vcpkg.git $vcpkgRoot
        Assert-ExitCode 'git clone of vcpkg'
    }
    Write-Host '    Bootstrapping vcpkg ...' -ForegroundColor DarkGray
    & (Join-Path $vcpkgRoot 'bootstrap-vcpkg.bat') -disableMetrics
    Assert-ExitCode 'vcpkg bootstrap'
}
if (-not (Test-Path -LiteralPath $vcpkgExe)) {
    Fail "vcpkg.exe was not produced at '$vcpkgExe'."
}
Write-Ok "vcpkg: $vcpkgExe"

# ---------------------------------------------------------------------------
# 6. Install the SDL3 dependencies with vcpkg
# ---------------------------------------------------------------------------
$triplet = 'x64-windows'

Write-Step "Installing SDL3 / SDL3_image / SDL3_mixer with vcpkg (triplet $triplet)"
Write-Host '    This downloads and builds the dependencies and can take several minutes ...' -ForegroundColor DarkGray

& $vcpkgExe install 'sdl3[vulkan]' sdl3-image sdl3-mixer --triplet $triplet --recurse --clean-after-build
Assert-ExitCode 'vcpkg install of the SDL3 dependencies'
Write-Ok 'SDL3 dependencies installed'

# ---------------------------------------------------------------------------
# 7. Configure and build
# ---------------------------------------------------------------------------
if ($Clean -and (Test-Path -LiteralPath $buildDir)) {
    Write-Step "Cleaning $buildDir"
    Remove-Item -LiteralPath $buildDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$toolchain = Join-Path $vcpkgRoot 'scripts\buildsystems\vcpkg.cmake'

if ($DeployOriginalData) { $deployOriginalDataFlag = 'ON' } else { $deployOriginalDataFlag = 'OFF' }

Write-Step "Configuring CMake ($BuildType, Ninja, FS_ORIGINAL_DATA=$OriginalData)"
$configureArgs = @(
    '-S', $root,
    '-B', $buildDir,
    '-G', 'Ninja',
    "-DCMAKE_BUILD_TYPE=$BuildType",
    "-DCMAKE_MAKE_PROGRAM=$ninja",
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
    "-DVCPKG_TARGET_TRIPLET=$triplet",
    "-DFS_ORIGINAL_DATA=$OriginalData",
    "-DFS_DEPLOY_ORIGINAL_DATA=$deployOriginalDataFlag"
)
& $cmake @configureArgs
Assert-ExitCode 'CMake configure'
Write-Ok 'CMake configured'

Write-Step 'Building'
& $cmake --build $buildDir --parallel
Assert-ExitCode 'Build'
Write-Ok 'Build finished'

# ---------------------------------------------------------------------------
# 8. Deploy the runtime DLLs next to the executable
# ---------------------------------------------------------------------------
$exeDir = Join-Path $buildDir 'game'
$exe    = Join-Path $exeDir 'revolt.exe'

if (-not (Test-Path -LiteralPath $exe)) {
    Fail "The build finished but '$exe' was not found."
}

$vcpkgBin = Join-Path $vcpkgRoot "installed\$triplet\bin"
if (Test-Path -LiteralPath $vcpkgBin) {
    Write-Step 'Copying SDL3 runtime DLLs next to revolt.exe'
    Get-ChildItem -LiteralPath $vcpkgBin -Filter '*.dll' -File |
        ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $exeDir -Force }
    Write-Ok "DLLs copied from $vcpkgBin"
}

# ---------------------------------------------------------------------------
# Done
# ---------------------------------------------------------------------------
Write-Host ''
Write-Host '  =================================================================' -ForegroundColor Green
Write-Host '   BUILD SUCCEEDED' -ForegroundColor Green
Write-Host '  =================================================================' -ForegroundColor Green
Write-Host ''
Write-Host "  Executable : $exe"
Write-Host '  Config file: %USERPROFILE%\.revolt\user.conf'
Write-Host ''
Write-Host '  Original Syndicate data:' -ForegroundColor Yellow
if ($DeployOriginalData) {
    Write-Host "    The '$OriginalData' data set is bundled next to the executable."
} else {
    Write-Host '    No original data is bundled by this build. Revolt auto-detects a'
    Write-Host '    GOG installation at runtime (registry and conventional paths).'
    Write-Host '    If your data is elsewhere, set "original_data_dir" to the folder'
    Write-Host '    that contains GAME01.DAT in %USERPROFILE%\.revolt\user.conf'
    Write-Host '    after the first run.'
}
Write-Host ''
