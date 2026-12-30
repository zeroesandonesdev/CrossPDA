<#
.SYNOPSIS
  Gets the pinned esptool for the hub's Windows package and checks it.

.DESCRIPTION
  hub-firmware-update design D1, task 3.2. Used by package-windows.ps1 and the
  CI hub-windows job.

  -OutDir <folder>: downloads (once, into -ToolsDir) Espressif's esptool
  5.3.0 Windows build, its source (the PyPI sdist) and the build workflow
  from the v5.3.0 tag, checks every SHA-256, and fills <folder> with what the
  app carries in resources\esptool:
    esptool.exe              the unchanged one-file build
    LICENSE.txt              esptool's licence (GPL-2.0-or-later)
    esptool-5.3.0.tar.gz     esptool's source code
    build_esptool.yml        the workflow that builds esptool.exe from it
    SOURCE.txt               what these are and where they come from
    THIRD-PARTY.txt          notices for what esptool.exe contains
    esptool.cfg              only "[esptool]": the hub runs esptool in this
                             folder, so esptool takes this file and doesn't
                             look in the user's folders
  then runs the check below on it.

  -VerifyDir <folder>: checks that <folder> holds those files and that its
  esptool.exe answers "version" as the hub runs it (output to a pipe, the
  hub's environment, in that folder).
#>
param(
    [string]$ToolsDir = (Join-Path $env:TEMP 'crosspda-hub-build'),
    [string]$OutDir,
    [string]$VerifyDir
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$Version = '5.3.0'
# The GitHub release asset digest, matched by the download.
$Zip = @{
    Url    = "https://github.com/espressif/esptool/releases/download/v$Version/esptool-v$Version-windows-amd64.zip"
    Sha256 = 'c86e30586e559f0ae5b41a828f21b4c69a7fc11a194e09391f5a2e31952b2471'
    File   = "esptool-v$Version-windows-amd64.zip"
}
# esptool.exe and LICENSE inside that zip.
$ExeSha256 = 'c674f46a5d7dc2ad70a0d306a7a4b6b5f8b014b4089c6b46d33f75def48ae514'
$LicenseSha256 = '189b1af95d661151e054cea10c91b3d754e4de4d3fecfb074c1fb29476f7167b'
# The source: PyPI's sdist (PyPI's own SHA-256; files on PyPI never change),
# rather than a GitHub tag archive, whose bytes GitHub doesn't promise to keep.
$Source = @{
    Url    = "https://files.pythonhosted.org/packages/82/ca/aa2a6aafe214b3338eb56c5dc941e7e83a0f9e8b9bd05ac91b5d1a6ee9c9/esptool-$Version.tar.gz"
    Sha256 = '0a077cb3ee8e60e223882c06ab7dae9b3686816c2547904d7472a42e6284e7de'
    File   = "esptool-$Version.tar.gz"
}
# The sdist has no CI files, so the workflow that builds esptool.exe comes
# from the tag as well.
$Workflow = @{
    Url    = "https://raw.githubusercontent.com/espressif/esptool/v$Version/.github/workflows/build_esptool.yml"
    Sha256 = '080414714699fd962e32cb04b9bb03115961fa42018e1a1670f39f239fdb018c'
    File   = 'build_esptool.yml'
}
$BundleFiles = 'esptool.exe', 'LICENSE.txt', $Source.File, $Workflow.File, 'SOURCE.txt', 'THIRD-PARTY.txt', 'esptool.cfg'

function Assert-Sha256($file, $expected) {
    $hash = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
    if ($hash -ne $expected) { throw "SHA-256 mismatch for ${file}: got $hash, expected $expected" }
}

# Downloads a file once into $ToolsDir and checks its SHA-256.
function Get-Pinned($item) {
    $file = Join-Path $ToolsDir $item.File
    if (-not (Test-Path $file)) {
        Write-Host "Downloading $($item.File)"
        Invoke-WebRequest -Uri $item.Url -OutFile "$file.part" -UseBasicParsing
        Move-Item "$file.part" $file
    }
    try {
        Assert-Sha256 $file $item.Sha256
    } catch {
        Remove-Item $file
        throw "$($_.Exception.Message). The download was deleted."
    }
    return $file
}

# Runs "esptool.exe version" in $dir as EsptoolRunner.kt's ProcessToolLauncher runs esptool.
function Test-Bundle($dir) {
    foreach ($f in $BundleFiles) {
        if (-not (Test-Path (Join-Path $dir $f))) { throw "No $f in $dir" }
    }
    $names = 'NO_COLOR', 'PYTHONUNBUFFERED', 'PYTHONIOENCODING', 'PYTHONUTF8', 'TERM'
    $names += @(Get-ChildItem Env: | Where-Object { $_.Name -like 'ESPTOOL_*' } | ForEach-Object { $_.Name })
    $saved = @{}
    foreach ($n in $names) { $saved[$n] = [Environment]::GetEnvironmentVariable($n) }
    $savedPreference = $ErrorActionPreference
    Push-Location $dir
    try {
        foreach ($n in $names) { [Environment]::SetEnvironmentVariable($n, $null) }
        $env:NO_COLOR = '1'; $env:PYTHONUNBUFFERED = '1'; $env:PYTHONIOENCODING = 'utf-8'; $env:PYTHONUTF8 = '1'
        $ErrorActionPreference = 'Continue'   # Windows PowerShell 5 turns a native program's stderr into errors
        $out = (& (Join-Path $dir 'esptool.exe') version 2>&1 | Out-String)
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $savedPreference
        Pop-Location
        foreach ($n in $names) { [Environment]::SetEnvironmentVariable($n, $saved[$n]) }
    }
    $lines = @($out -split "`r?`n" | Where-Object { $_ -ne '' -and $_ -notlike 'Loaded custom configuration from *' })
    if ($code -ne 0 -or $lines.Count -ne 2 -or $lines[0] -ne "esptool v$Version" -or $lines[1] -ne $Version) {
        throw "esptool.exe in $dir didn't answer 'version' as expected (exit $code):`n$out"
    }
    Write-Host "esptool checked: $(Join-Path $dir 'esptool.exe') ($($lines[0]))"
}

if ($VerifyDir) {
    Test-Bundle $VerifyDir
    return
}
if (-not $OutDir) { throw 'Give -OutDir <folder> or -VerifyDir <folder>' }

New-Item -ItemType Directory -Force $ToolsDir | Out-Null
$zip = Get-Pinned $Zip
$src = Get-Pinned $Source
$yml = Get-Pinned $Workflow
$unpacked = Join-Path $ToolsDir "esptool-$Version"
if (-not (Test-Path (Join-Path $unpacked '.verified'))) {
    if (Test-Path $unpacked) { Remove-Item -Recurse -Force $unpacked }
    Expand-Archive -Path $zip -DestinationPath $unpacked
    New-Item -ItemType File (Join-Path $unpacked '.verified') | Out-Null
}
$exe = Join-Path $unpacked 'esptool-windows-amd64\esptool.exe'
$license = Join-Path $unpacked 'esptool-windows-amd64\LICENSE'
Assert-Sha256 $exe $ExeSha256
Assert-Sha256 $license $LicenseSha256

if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
New-Item -ItemType Directory $OutDir | Out-Null
Copy-Item $exe $OutDir
Copy-Item $license (Join-Path $OutDir 'LICENSE.txt')
Copy-Item $src $OutDir
Copy-Item $yml $OutDir
Copy-Item (Join-Path $PSScriptRoot 'esptool-THIRD-PARTY.txt') (Join-Path $OutDir 'THIRD-PARTY.txt')
Set-Content -Path (Join-Path $OutDir 'esptool.cfg') -Value '[esptool]' -Encoding ASCII
Set-Content -Path (Join-Path $OutDir 'SOURCE.txt') -Encoding ASCII -Value @"
esptool $Version, Copyright Espressif Systems and the esptool contributors.
Free software under the GNU General Public License, version 2 or later
(LICENSE.txt).

CrossPDA Hub runs esptool.exe as a separate program to write firmware to the
X4 Pro. It is the unchanged Windows build from Espressif's release:
  $($Zip.Url)
  (zip SHA-256 $($Zip.Sha256),
   esptool.exe SHA-256 $ExeSha256)

Its complete source code is in this folder:
  $($Source.File)   (from PyPI, SHA-256 $($Source.Sha256))
  $($Workflow.File)  (the workflow that builds esptool.exe, from the v$Version tag)
The same source is at https://github.com/espressif/esptool/tree/v$Version

THIRD-PARTY.txt lists the other software inside esptool.exe and its notices.
"@

Test-Bundle $OutDir
