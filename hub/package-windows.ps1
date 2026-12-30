<#
.SYNOPSIS
  Builds the CrossPDA Hub Windows installers (MSI and Setup.exe) on this PC.

.DESCRIPTION
  Downloads a portable JDK 17 (Temurin), the WiX 3.14.1 tools, Inno Setup
  6.7.4 and esptool 5.3.0 into one folder, checks their SHA-256 before use,
  runs Gradle's packageMsi (with esptool in the app's resources), checks the
  packaged esptool runs, then wraps the MSI in "CrossPDA Hub Setup.exe"
  (packaging\windows\setup.iss). Nothing is installed and no administrator
  rights are needed: delete the tools folder to remove everything (JDK, WiX,
  Inno Setup, Gradle cache, build copy).

  Run it from PowerShell, also straight from the WSL folder:
    powershell -ExecutionPolicy Bypass -File \\wsl.localhost\<distro>\home\<you>\CrossPDA\hub\package-windows.ps1

  When run from a \\wsl$ or \\wsl.localhost path, the hub sources are copied
  to the tools folder first: Gradle does not build reliably on those paths.

.PARAMETER ToolsDir
  Where the tools, the Gradle cache and the build copy go.
  Default: %TEMP%\crosspda-hub-build.
#>
param(
    [string]$ToolsDir = (Join-Path $env:TEMP 'crosspda-hub-build')
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest is very slow with the progress bar
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

# Pinned downloads. The SHA-256 values were checked against the publishers'
# own checksums (see hub/README.md, "Packaging").
$Jdk = @{
    Url    = 'https://github.com/adoptium/temurin17-binaries/releases/download/jdk-17.0.21.1%2B2/OpenJDK17U-jdk_x64_windows_hotspot_17.0.21.1_2.zip'
    Sha256 = 'eafba0944f777abdc74d5aad16049c9b5a1275b6ce99e2939ba9f7f3e6f08c87'
    File   = 'OpenJDK17U-jdk_x64_windows_hotspot_17.0.21.1_2.zip'
    Dir    = 'jdk'
}
$Wix = @{
    Url    = 'https://github.com/wixtoolset/wix3/releases/download/wix3141rtm/wix314-binaries.zip'
    Sha256 = '6ac824e1642d6f7277d0ed7ea09411a508f6116ba6fae0aa5f2c7daa2ff43d31'
    File   = 'wix314-binaries.zip'
    Dir    = 'wix'
}
# Inno Setup's own signed installer. Run with /PORTABLE=1 it only unpacks
# Inno Setup into a folder: its setup.iss then sets Uninstallable=no, and it
# has no [Registry] entries, so no uninstall entry, Start menu folder or file
# association is made (see hub/README.md, "Packaging").
$Inno = @{
    Url    = 'https://github.com/jrsoftware/issrc/releases/download/is-6_7_4/innosetup-6.7.4.exe'
    Sha256 = 'a549929319f9120716677c685535ca4671e4b937b5fdc87e2585f32d8eb30e8c'
    File   = 'innosetup-6.7.4.exe'
    Dir    = 'innosetup-6.7.4'
}

# Downloads a tool once and checks its SHA-256; returns the file's path.
function Get-Download($tool) {
    $file = Join-Path $ToolsDir $tool.File
    if (-not (Test-Path $file)) {
        Write-Host "Downloading $($tool.File)"
        Invoke-WebRequest -Uri $tool.Url -OutFile "$file.part" -UseBasicParsing
        Move-Item "$file.part" $file
    }
    $hash = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
    if ($hash -ne $tool.Sha256) {
        Remove-Item $file
        throw "SHA-256 mismatch for $($tool.File): got $hash, expected $($tool.Sha256). The download was deleted."
    }
    return $file
}

function Get-Tool($tool) {
    $dest = Join-Path $ToolsDir $tool.Dir
    if (Test-Path (Join-Path $dest '.verified')) { return $dest }
    $zip = Get-Download $tool
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Expand-Archive -Path $zip -DestinationPath $dest
    New-Item -ItemType File (Join-Path $dest '.verified') | Out-Null
    return $dest
}

function Get-InnoSetup($tool) {
    $dest = Join-Path $ToolsDir $tool.Dir
    if (Test-Path (Join-Path $dest '.verified')) { return $dest }
    $exe = Get-Download $tool
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Write-Host "Unpacking $($tool.File) (portable mode, nothing is installed)"
    $log = Join-Path $ToolsDir 'innosetup-unpack.log'
    # /CURRENTUSER: no administrator prompt. /PORTABLE=1: no uninstall entry,
    # no shortcuts, no file association.
    $p = Start-Process -FilePath $exe -Wait -PassThru -ArgumentList @(
        '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/PORTABLE=1',
        '/NOICONS', "/DIR=`"$dest`"", "/LOG=`"$log`"")
    if ($p.ExitCode -ne 0) { throw "Unpacking Inno Setup failed ($($p.ExitCode)); see $log" }
    if (-not (Test-Path (Join-Path $dest 'ISCC.exe'))) { throw "No ISCC.exe under $dest" }
    New-Item -ItemType File (Join-Path $dest '.verified') | Out-Null
    return $dest
}

New-Item -ItemType Directory -Force $ToolsDir | Out-Null
$jdkRoot = Get-Tool $Jdk
$wixDir = Get-Tool $Wix
$innoDir = Get-InnoSetup $Inno
# The JDK zip holds one folder (jdk-17.0.21.1+2).
$javaHome = (Get-ChildItem -Directory $jdkRoot | Select-Object -First 1).FullName
if (-not (Test-Path (Join-Path $javaHome 'bin\java.exe'))) { throw "No java.exe under $jdkRoot" }
if (-not (Test-Path (Join-Path $wixDir 'candle.exe'))) { throw "No candle.exe under $wixDir" }

# The hub needs ../LICENSE and ../test/pim_fixtures next to it.
$hubDir = $PSScriptRoot
$repoDir = Split-Path -Parent $hubDir
if ($hubDir -like '\\wsl*') {
    $copy = Join-Path $ToolsDir 'src'
    Write-Host "Copying the sources from $repoDir to $copy"
    robocopy $hubDir (Join-Path $copy 'hub') /MIR /XD build .gradle .kotlin /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy of hub failed ($LASTEXITCODE)" }
    robocopy (Join-Path $repoDir 'test\pim_fixtures') (Join-Path $copy 'test\pim_fixtures') /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy of test\pim_fixtures failed ($LASTEXITCODE)" }
    Copy-Item (Join-Path $repoDir 'LICENSE') (Join-Path $copy 'LICENSE') -Force
    $hubDir = Join-Path $copy 'hub'
}

# esptool, its source and notices, checked (packaging\windows\get-esptool.ps1).
$esptoolBundle = Join-Path $ToolsDir 'esptool-bundle'
& (Join-Path $hubDir 'packaging\windows\get-esptool.ps1') -ToolsDir $ToolsDir -OutDir $esptoolBundle

$env:JAVA_HOME = $javaHome
$env:Path = "$javaHome\bin;$env:Path"
$env:GRADLE_USER_HOME = Join-Path $ToolsDir 'gradle-home'
# Use the checked WiX 3.14.1 instead of the Compose plugin's own unchecked WiX 3.11 download.
$env:WIX_PATH = $wixDir

Push-Location $hubDir
try {
    & .\gradlew.bat --no-daemon '-Pcompose.desktop.application.downloadWix=false' "-Phub.esptoolDir=$esptoolBundle" :desktop:packageMsi
    if ($LASTEXITCODE -ne 0) { throw "Gradle failed ($LASTEXITCODE)" }
} finally {
    Pop-Location
}

$msi = Get-ChildItem (Join-Path $hubDir 'desktop\build\compose\binaries\main\msi\*.msi') | Select-Object -First 1
if (-not $msi) { throw 'Gradle finished but no MSI was found' }

# The packaged esptool, where bundledEsptool() looks for it, must run as the hub runs it.
$packagedEsptool = Join-Path $hubDir 'desktop\build\compose\binaries\main\app\CrossPDA Hub\app\resources\esptool'
if (-not (Test-Path (Join-Path $packagedEsptool 'esptool.exe'))) { throw "No esptool.exe at $packagedEsptool" }
& (Join-Path $hubDir 'packaging\windows\get-esptool.ps1') -VerifyDir $packagedEsptool

# Setup.exe: the MSI plus the keep-or-remove-data choice for an installed copy.
$version = (Select-String -Path (Join-Path $hubDir 'gradle.properties') -Pattern '^hub\.version=(.+)$').Matches[0].Groups[1].Value.Trim()
$setupDir = Join-Path $hubDir 'desktop\build\compose\binaries\main\setup'
& (Join-Path $innoDir 'ISCC.exe') /Qp "/DAppVersion=$version" "/DMsiPath=$($msi.FullName)" "/O$setupDir" (Join-Path $hubDir 'packaging\windows\setup.iss')
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed ($LASTEXITCODE)" }
$setup = Join-Path $setupDir 'CrossPDA Hub Setup.exe'
if (-not (Test-Path $setup)) { throw 'Inno Setup finished but no Setup.exe was found' }

Write-Host ''
Write-Host "MSI:       $($msi.FullName)"
Write-Host "Setup.exe: $setup"
