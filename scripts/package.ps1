# SPDX-License-Identifier: MIT
# Packages a built WinSerial into build\dist:
#   WinSerial-portable-<version>.zip   WinSerial.exe + README + LICENSE + LICENSES/Apache-2.0.txt
#   WinSerial-setup-<version>.exe      Inno Setup installer (needs ISCC.exe, Inno Setup 6)
#   SHA256SUMS.txt                  checksums of the files above
#
#   .\scripts\package.ps1 -Version 0.2.0
#   .\scripts\package.ps1 -Version 0.2.0-rc1 -BuildDir build -SkipInstaller
#
# The build must have been configured with the same version (-DWINSERIAL_VERSION=<version>);
# the script checks WinSerial.exe --version.
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$BuildDir = "",
    [string]$Config = "Release",
    [switch]$SkipInstaller
)
$ErrorActionPreference = "Stop"

if ($Version -notmatch '^(\d+\.\d+\.\d+)(-[0-9A-Za-z.-]+)?$') { throw "Version '$Version' is not semver (X.Y.Z or X.Y.Z-suffix)" }
$numeric = $Matches[1]

$root = Resolve-Path "$PSScriptRoot\.."
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
$bin = Join-Path (Resolve-Path $BuildDir) $Config
$exe = Join-Path $bin "WinSerial.exe"
if (-not (Test-Path $exe)) { throw "Missing $exe - build first" }

$reported = (& $exe --version | Select-Object -First 1)
if ($reported -notmatch "^WinSerial v$([regex]::Escape($Version)) ") {
    throw "WinSerial.exe reports '$reported', expected version $Version (configure with `"-DWINSERIAL_VERSION=$Version`", quoted in PowerShell)"
}

$dist = Join-Path $root "build\dist"
New-Item -ItemType Directory -Force $dist | Out-Null

# Portable zip
$stage = Join-Path $dist "WinSerial-$Version"
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$stage\LICENSES" | Out-Null
Copy-Item $exe, "$root\README.md", "$root\LICENSE" $stage
Copy-Item "$root\LICENSES\Apache-2.0.txt" "$stage\LICENSES"
$zip = Join-Path $dist "WinSerial-portable-$Version.zip"
Remove-Item -Force $zip -ErrorAction SilentlyContinue
Compress-Archive -Path "$stage\*" -DestinationPath $zip
Remove-Item -Recurse -Force $stage
Write-Host "Created $zip"

# Installer
if (-not $SkipInstaller) {
    $iscc = @(
        (Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source,
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
    ) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $iscc) { throw "ISCC.exe (Inno Setup 6) not found; install it or use -SkipInstaller" }
    & $iscc /Q "/DAppVersion=$Version" "/DAppVersionNumeric=$numeric" "/DBuildDir=$bin" "/DOutputDir=$dist" (Join-Path $root "installer\WinSerial.iss")
    if ($LASTEXITCODE -ne 0) { throw "ISCC failed ($LASTEXITCODE)" }
    Write-Host "Created $(Join-Path $dist "WinSerial-setup-$Version.exe")"
}

# Checksums of this version's files (sha256sum format: "<hash>  <name>").
# LF line endings: with CRLF, "sha256sum -c" reads the CR as part of the file name and fails.
$sums = Join-Path $dist "SHA256SUMS.txt"
$files = @(Get-ChildItem -Path $dist -File | Where-Object { $_.Name -like "WinSerial-*-$Version.*" } | Sort-Object Name)
if ($files.Count -eq 0) { throw "No packages for $Version in $dist" }
$lines = $files | ForEach-Object { "$((Get-FileHash -Algorithm SHA256 -Path $_.FullName).Hash.ToLower())  $($_.Name)" }
[System.IO.File]::WriteAllText($sums, (($lines -join "`n") + "`n"), [System.Text.Encoding]::ASCII)
Write-Host "Created $sums"
Get-Content $sums | ForEach-Object { Write-Host "  $_" }
