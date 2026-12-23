# Makes the Windows installer from a finished Release build:
#
#   1. gathers the application, its libraries and its data in <BuildDir>\package;
#   2. stops if a file is missing;
#   3. runs the packaged application on packaging/check_package.phon, without Qt on the PATH;
#   4. compiles setup.iss with Inno Setup.
#
# Run it from a Visual Studio developer prompt (the Visual C++ libraries are copied from there):
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\build_installer.ps1 -BuildDir <build folder> `
#       -QtDir C:\Qt\6.11.3\msvc2022_64 -LibraryDirs <folder of sndfile.dll>,<folder of qscintilla2_qt6.dll>
#
# The installer is packaging\windows\setup_phonometrica.exe. The workflow .github/workflows/windows.yml runs this script.

param(
    # Build folder of CMake, which contains phonometrica.exe and the folders docs, models and espeak-ng-data.
    [Parameter(Mandatory = $true)] [string] $BuildDir,
    # Folder of Qt for the compiler, which contains bin\windeployqt.exe.
    [Parameter(Mandatory = $true)] [string] $QtDir,
    # Folders where sndfile.dll and qscintilla2_qt6.dll are looked for, after the folder bin of Qt.
    [string[]] $LibraryDirs = @(),
    # Also open the main window for a few seconds. The application then uses, and writes, the settings of the user.
    [switch] $CheckWindow
)

Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'

$source = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$build = (Resolve-Path $BuildDir).Path
$qt = (Resolve-Path $QtDir).Path
$package = Join-Path $build 'package'

# With -File, "a,b" arrives as a single string.
$LibraryDirs = @($LibraryDirs | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

# ---- Version number, from CMakeLists.txt ----

$cmake = Get-Content (Join-Path $source 'CMakeLists.txt') -Raw
$version = (@('MAJOR', 'MINOR', 'MICRO') | ForEach-Object {
    if ($cmake -notmatch "set\(PHON_VERSION_$_\s+(\d+)\)") { throw "PHON_VERSION_$_ was not found in CMakeLists.txt" }
    $Matches[1]
}) -join '.'
Write-Host "Phonometrica $version"

# ---- 1. Files of the application ----

if (Test-Path $package) { Remove-Item $package -Recurse -Force }
New-Item $package -ItemType Directory | Out-Null

Copy-Item (Join-Path $build 'phonometrica.exe') $package
foreach ($folder in 'docs', 'models', 'espeak-ng-data') {
    Copy-Item (Join-Path $build $folder) $package -Recurse
}

foreach ($dll in 'sndfile.dll', 'qscintilla2_qt6.dll') {
    $found = @($LibraryDirs) + (Join-Path $qt 'bin') + (Join-Path $qt 'lib') |
        ForEach-Object { Join-Path $_ $dll } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $found) { throw "$dll was not found: give its folder with -LibraryDirs" }
    Copy-Item $found $package
}

# The Visual C++ libraries are installed next to the application, so that users need not install them. windeployqt would
# only add their installer, which setup.iss does not run.
if (-not $env:VCToolsRedistDir) { throw 'VCToolsRedistDir is not set: run this script from a Visual Studio developer prompt' }
$crt = @(Get-ChildItem (Join-Path $env:VCToolsRedistDir 'x64') -Directory -Filter 'Microsoft.VC*.CRT')
if ($crt.Count -ne 1) { throw "The Visual C++ libraries were not found in $env:VCToolsRedistDir" }
Copy-Item (Join-Path $crt[0].FullName '*.dll') $package

& (Join-Path $qt 'bin\windeployqt.exe') --release --no-translations --no-compiler-runtime --no-opengl-sw `
    --no-system-d3d-compiler --no-system-dxc-compiler `
    (Join-Path $package 'phonometrica.exe') (Join-Path $package 'qscintilla2_qt6.dll')
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed (exit status $LASTEXITCODE)" }

# ---- 2. Missing files ----

$required = @(
    'phonometrica.exe', 'sndfile.dll', 'qscintilla2_qt6.dll'
    'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'Qt6Svg.dll', 'Qt6PrintSupport.dll', 'Qt6Network.dll'
    'vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll'
    'platforms\qwindows.dll'
    'iconengines\qsvgicon.dll'
    'imageformats\qsvg.dll'
    'imageformats\qtiff.dll'            # TIFF export: module Qt Image Formats
    'tls\qschannelbackend.dll'          # HTTPS: models, plugins, updates
    'docs\index.html'
    'models\ggml-silero-*.bin'
    'espeak-ng-data\phontab', 'espeak-ng-data\phonindex', 'espeak-ng-data\phondata'
    'espeak-ng-data\en_dict', 'espeak-ng-data\fr_dict'
)
$missing = @($required | Where-Object { -not (Test-Path (Join-Path $package $_)) })
if ($missing.Count -gt 0) { throw "Missing from the package: $($missing -join ', ')" }

# ---- 3. Check of the packaged application ----

# Runs the packaged application and stops if it fails or does not end. A missing DLL gives the exit status 0xC0000135.
function Test-Application([string] $Title, [string[]] $Arguments, [int] $Seconds) {
    $out = Join-Path $build 'check-out.txt'
    $err = Join-Path $build 'check-err.txt'
    $options = @{
        FilePath = Join-Path $package 'phonometrica.exe'
        WorkingDirectory = $source
        PassThru = $true
        RedirectStandardOutput = $out
        RedirectStandardError = $err
    }
    if ($Arguments.Count -gt 0) { $options.ArgumentList = $Arguments }
    $process = Start-Process @options
    $null = $process.Handle # without this, ExitCode stays empty in Windows PowerShell
    $ended = $process.WaitForExit($Seconds * 1000)
    if (-not $ended) { $process.Kill(); $process.WaitForExit() }
    Get-Content $out, $err -Encoding UTF8 | Out-Host
    if (-not $ended) { throw "${Title}: the application did not end after $Seconds seconds" }
    if ($process.ExitCode -ne 0) { throw ('{0}: exit status {1} (0x{1:X8})' -f $Title, $process.ExitCode) }
    Write-Host "${Title}: passed"
}

$path = $env:Path
try {
    # Only the folders of Windows: a library that is not in the package must not be found elsewhere.
    $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
    Test-Application 'Script' @('-r', 'packaging/check_package.phon') 120
    if ($CheckWindow) {
        $env:PHON_GUI_SMOKE = '5' # seconds before the application quits
        Test-Application 'Main window' @() 120
    }
}
finally {
    $env:Path = $path
    Remove-Item Env:PHON_GUI_SMOKE -ErrorAction SilentlyContinue
}

# ---- 4. Installer ----

$iscc = @(
    Get-Command 'iscc.exe' -ErrorAction SilentlyContinue | ForEach-Object { $_.Source }
    @(${env:ProgramFiles(x86)}, $env:ProgramFiles, "$env:LOCALAPPDATA\Programs") | Where-Object { $_ } |
        ForEach-Object { Join-Path $_ 'Inno Setup 6\ISCC.exe' } | Where-Object { Test-Path $_ }
) | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 was not found' }

& $iscc /Qp "/DMyAppVersion=$version" "/DSourceRoot=$source" "/DBuildDir=$package" (Join-Path $PSScriptRoot 'setup.iss')
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed (exit status $LASTEXITCODE)" }

$installer = Get-Item (Join-Path $PSScriptRoot 'setup_phonometrica.exe')
Write-Host ('{0}: {1:N1} MB' -f $installer.FullName, ($installer.Length / 1MB))
