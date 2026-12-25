<#
.SYNOPSIS
  Builds the CrossPDA Hub Windows installer (MSI) on this PC.

.DESCRIPTION
  Downloads a portable JDK 17 (Temurin) and the WiX 3.14.1 tools into one
  folder, checks their SHA-256 before use, and runs Gradle's packageMsi.
  Nothing is installed and no administrator rights are needed: delete the
  tools folder to remove everything (JDK, WiX, Gradle cache, build copy).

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

function Get-Tool($tool) {
    $zip = Join-Path $ToolsDir $tool.File
    $dest = Join-Path $ToolsDir $tool.Dir
    if (Test-Path (Join-Path $dest '.verified')) { return $dest }
    if (-not (Test-Path $zip)) {
        Write-Host "Downloading $($tool.File)"
        Invoke-WebRequest -Uri $tool.Url -OutFile "$zip.part" -UseBasicParsing
        Move-Item "$zip.part" $zip
    }
    $hash = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLowerInvariant()
    if ($hash -ne $tool.Sha256) {
        Remove-Item $zip
        throw "SHA-256 mismatch for $($tool.File): got $hash, expected $($tool.Sha256). The download was deleted."
    }
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Expand-Archive -Path $zip -DestinationPath $dest
    New-Item -ItemType File (Join-Path $dest '.verified') | Out-Null
    return $dest
}

New-Item -ItemType Directory -Force $ToolsDir | Out-Null
$jdkRoot = Get-Tool $Jdk
$wixDir = Get-Tool $Wix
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

$env:JAVA_HOME = $javaHome
$env:Path = "$javaHome\bin;$env:Path"
$env:GRADLE_USER_HOME = Join-Path $ToolsDir 'gradle-home'
# Use the checked WiX 3.14.1 instead of the Compose plugin's own unchecked WiX 3.11 download.
$env:WIX_PATH = $wixDir

Push-Location $hubDir
try {
    & .\gradlew.bat --no-daemon '-Pcompose.desktop.application.downloadWix=false' :desktop:packageMsi
    if ($LASTEXITCODE -ne 0) { throw "Gradle failed ($LASTEXITCODE)" }
} finally {
    Pop-Location
}

$msi = Get-ChildItem (Join-Path $hubDir 'desktop\build\compose\binaries\main\msi\*.msi') | Select-Object -First 1
if (-not $msi) { throw 'Gradle finished but no MSI was found' }
Write-Host ''
Write-Host "MSI: $($msi.FullName)"
