<#
.SYNOPSIS
  Builds Rallypoint and produces release artifacts in release/:
    obs-rallypoint-<version>-windows-x64.zip            portable: extract into the OBS folder
    obs-rallypoint-<version>-windows-x64-pdb.zip        debug symbols (crash reports)
    obs-rallypoint-<version>-Windows-Installer.exe      only if Inno Setup 6 is installed (unsigned)

.EXAMPLE
  ./scripts/package.ps1
  ./scripts/package.ps1 -CMake "C:\tools\cmake\bin\cmake.exe" -Config Release
#>
param(
    [string]$CMake = "cmake",
    [string]$Config = "RelWithDebInfo",
    [string]$BuildDir = "build_x64"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
# No cmake on PATH? Use the project-local copy in .tools/ if present.
if ($CMake -eq "cmake" -and -not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    $local = Get-ChildItem (Join-Path $root ".tools") -Filter cmake.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($local) { $CMake = $local.FullName }
}

$spec = Get-Content buildspec.json -Raw | ConvertFrom-Json
$version = $spec.version
$name = $spec.name
Write-Host "Packaging $name $version ($Config)"

# Native tools: judge success by exit code. Windows PowerShell turns any stderr line (e.g. a
# CMake dev warning while it regenerates) into an error, which "Stop" would treat as fatal.
function Invoke-Native([string]$what, [scriptblock]$cmd) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try { & $cmd 2>&1 | ForEach-Object { "$_" } | Write-Host } finally { $ErrorActionPreference = $previous }
    if ($LASTEXITCODE) { throw "$what failed (exit code $LASTEXITCODE)" }
}

if (-not (Test-Path "$BuildDir\CMakeCache.txt")) {
    Invoke-Native "configure" { & $CMake -S . -B $BuildDir -G "Visual Studio 17 2022" -A x64 -DRALLYPOINT_BUILD_PLUGIN=ON }
}
Invoke-Native "build" { & $CMake --build $BuildDir --config $Config --target $name }

$pkg = Join-Path $root "release\Package"
if (Test-Path $pkg) { Remove-Item -Recurse -Force $pkg }
Invoke-Native "install" { & $CMake --install $BuildDir --config $Config --prefix $pkg }

# Licence next to the data files, symbols in their own archive.
$dataDir = Join-Path $pkg "data\obs-plugins\$name"
Copy-Item LICENSE (Join-Path $dataDir "LICENSE.txt")
$pdbs = Get-ChildItem -Recurse $pkg -Filter *.pdb
$out = Join-Path $root "release"
$zip = Join-Path $out "$name-$version-windows-x64.zip"
$pdbZip = Join-Path $out "$name-$version-windows-x64-pdb.zip"
foreach ($f in @($zip, $pdbZip)) { if (Test-Path $f) { Remove-Item $f } }
if ($pdbs) {
    Compress-Archive -Path $pdbs.FullName -DestinationPath $pdbZip
    $pdbs | Remove-Item
}
Compress-Archive -Path (Join-Path $pkg "*") -DestinationPath $zip
Write-Host "Portable zip: $zip"

$iscc = @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") |
    Where-Object { Test-Path $_ } | Select-Object -First 1
$iss = Join-Path $BuildDir "installer-Windows.generated.iss"
if ($iscc -and (Test-Path $iss)) {
    & $iscc "/O$out" $iss
    if ($LASTEXITCODE) { throw "installer build failed" }
    Write-Host "Installer (unsigned) written to $out"
} else {
    Write-Host "Inno Setup 6 not found: skipped the installer (the portable zip is complete)."
}
