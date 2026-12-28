# Makes the Windows installer from a finished Release build, or from the application built by GitHub:
#
#   1. gathers the application, its libraries and its data in <BuildDir>\package (or unpacks the application);
#   2. stops if a file is missing;
#   3. with -Sign, signs the application and the libraries that have no signature;
#   4. runs the packaged application on packaging/check_package.phon, without Qt on the PATH;
#   5. compiles setup.iss with Inno Setup, which signs the installer and the uninstaller with -Sign.
#
# From a build, run it from a Visual Studio developer prompt (the Visual C++ libraries are copied from there):
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\build_installer.ps1 -BuildDir <build folder> `
#       -QtDir C:\Qt\6.11.3\msvc2022_64 -LibraryDirs <folder of sndfile.dll>,<folder of qscintilla2_qt6.dll>
#
# To sign the application built by GitHub (.github/workflows/windows.yml), download phonometrica-windows-unsigned.zip from
# the page of the run, make the certificate available (with a certificate in the cloud, log in to its program), then, from
# any prompt:
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\build_installer.ps1 -Sign `
#       -Application <folder>\phonometrica-windows-unsigned.zip
#
# This needs Inno Setup 6 and signtool, which is in the Windows SDK. The source tree must be at the commit of the run.
#
# The installer is packaging\windows\setup_phonometrica.exe.

[CmdletBinding(DefaultParameterSetName = 'Build')]
param(
    # Build folder of CMake, which contains phonometrica.exe and the folders docs, models and espeak-ng-data.
    [Parameter(Mandatory = $true, ParameterSetName = 'Build')] [string] $BuildDir,
    # Folder of Qt for the compiler, which contains bin\windeployqt.exe.
    [Parameter(Mandatory = $true, ParameterSetName = 'Build')] [string] $QtDir,
    # Folders where sndfile.dll and qscintilla2_qt6.dll are looked for, after the folder bin of Qt.
    [Parameter(ParameterSetName = 'Build')] [string[]] $LibraryDirs = @(),
    # Application built by GitHub: the archive, or the folder where it was unpacked. The files are copied in a new folder
    # next to it, whose name ends in "-signing".
    [Parameter(Mandatory = $true, ParameterSetName = 'Application')] [string] $Application,
    # Also open the main window for a few seconds. The application then uses, and writes, the settings of the user.
    [switch] $CheckWindow,
    # Sign the application and the installer.
    [switch] $Sign,
    # Thumbprint of the certificate, needed only if the user has several valid certificates for signing code.
    [string] $Certificate = '',
    # Server that dates the signatures, which then remain valid after the certificate expires.
    [string] $TimestampUrl = 'http://time.certum.pl'
)

Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'

$source = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if ($PSCmdlet.ParameterSetName -eq 'Build') {
    $build = (Resolve-Path $BuildDir).Path
    $qt = (Resolve-Path $QtDir).Path
}
else {
    $given = (Resolve-Path $Application).Path
    $build = ($given.TrimEnd('\') -replace '\.zip$', '') + '-signing'
    New-Item $build -ItemType Directory -Force | Out-Null
}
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

# ---- Certificate ----

# Looked for first, so that the script stops at once if the certificate is not available.
if ($Sign) {
    $signtool = @(
        Get-Command 'signtool.exe' -ErrorAction SilentlyContinue | ForEach-Object { $_.Source }
        Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\signtool.exe" -ErrorAction SilentlyContinue |
            Sort-Object { [version] $_.Directory.Parent.Name } -Descending | ForEach-Object { $_.FullName }
    ) | Select-Object -First 1
    if (-not $signtool) { throw 'signtool.exe was not found: install the Windows SDK' }

    $certificates = @(Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.NotAfter -gt (Get-Date) -and (-not $Certificate -or $_.Thumbprint -eq $Certificate) })
    if ($certificates.Count -eq 0) { throw 'No valid certificate for signing code was found: is it connected?' }
    if ($certificates.Count -gt 1) {
        $certificates | ForEach-Object { Write-Host "$($_.Thumbprint)  $($_.Subject)  (until $($_.NotAfter))" }
        throw 'Several certificates can sign code: choose one of the above with -Certificate <thumbprint>'
    }
    $thumbprint = $certificates[0].Thumbprint
    Write-Host "Certificate: $($certificates[0].Subject), valid until $($certificates[0].NotAfter)"
}

# ---- 1. Files of the application ----

if (Test-Path $package) { Remove-Item $package -Recurse -Force }
New-Item $package -ItemType Directory | Out-Null

if ($PSCmdlet.ParameterSetName -eq 'Build') {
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
}
else {
    if (Test-Path $given -PathType Leaf) { Expand-Archive -LiteralPath $given -DestinationPath $package }
    else { Copy-Item (Join-Path $given '*') $package -Recurse }
    # The mark of downloaded files.
    Get-ChildItem $package -Recurse -File | Unblock-File
}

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

# The version of the installer comes from CMakeLists.txt, that of the application from windows.rc.
$built = (Get-Item (Join-Path $package 'phonometrica.exe')).VersionInfo.ProductVersion
if (-not "$built".StartsWith("$version.")) { throw "The application has the version $built, but CMakeLists.txt has $version" }

# ---- 3. Signature of the application ----

# In a single call: some certificates ask for a code at each call.
if ($Sign) {
    $files = @(Get-ChildItem $package -Recurse -File | Where-Object { $_.Extension -in '.exe', '.dll' } |
        Where-Object { (Get-AuthenticodeSignature -LiteralPath $_.FullName).Status -eq 'NotSigned' } |
        ForEach-Object { $_.FullName })
    if ($files.Count -gt 0) {
        & $signtool sign /sha1 $thumbprint /fd sha256 /tr $TimestampUrl /td sha256 $files
        if ($LASTEXITCODE -ne 0) { throw "signtool failed (exit status $LASTEXITCODE)" }
    }
    $signature = Get-AuthenticodeSignature -LiteralPath (Join-Path $package 'phonometrica.exe')
    if ($signature.Status -ne 'Valid') { throw "The signature of the application is not valid: $($signature.StatusMessage)" }
}

# ---- 4. Check of the packaged application ----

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

# ---- 5. Installer ----

$iscc = @(
    Get-Command 'iscc.exe' -ErrorAction SilentlyContinue | ForEach-Object { $_.Source }
    @(${env:ProgramFiles(x86)}, $env:ProgramFiles, "$env:LOCALAPPDATA\Programs") | Where-Object { $_ } |
        ForEach-Object { Join-Path $_ 'Inno Setup 6\ISCC.exe' } | Where-Object { Test-Path $_ }
) | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 was not found' }

# Inno Setup runs the command called "phonometrica" for the uninstaller, then for the installer: it replaces $q by a
# quotation mark and $f by the name of the file.
$signing = @()
if ($Sign) {
    $command = '$q{0}$q sign /sha1 {1} /fd sha256 /tr {2} /td sha256 $f' -f $signtool, $thumbprint, $TimestampUrl
    $signing = @('/DSignInstaller', "/Sphonometrica=$command")
}
& $iscc /Qp "/DMyAppVersion=$version" "/DSourceRoot=$source" "/DBuildDir=$package" $signing (Join-Path $PSScriptRoot 'setup.iss')
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed (exit status $LASTEXITCODE)" }

$installer = Get-Item (Join-Path $PSScriptRoot 'setup_phonometrica.exe')
if ($Sign) {
    $signature = Get-AuthenticodeSignature -LiteralPath $installer.FullName
    if ($signature.Status -ne 'Valid') { throw "The signature of the installer is not valid: $($signature.StatusMessage)" }
    Write-Host 'Signed: the installer can be added to the release'
}
else { Write-Host 'NOT SIGNED, for tests only' }
Write-Host ('{0}: {1:N1} MB' -f $installer.FullName, ($installer.Length / 1MB))
