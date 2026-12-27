param([string]$Toolchain = '')

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

if (-not $Toolchain) {
    $gpp = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($gpp) { $Toolchain = Split-Path $gpp.Source }
    elseif (Test-Path 'D:\om-toolchain\mingw64\bin\g++.exe') { $Toolchain = 'D:\om-toolchain\mingw64\bin' }
    elseif (Test-Path 'C:\msys64\mingw64\bin\g++.exe') { $Toolchain = 'C:\msys64\mingw64\bin' }
    else { throw "MinGW-w64 g++ not found. Install it or pass -Toolchain <mingw64\bin path>." }
}

$env:PATH = "$Toolchain;$env:PATH"
$cc = Join-Path $Toolchain 'g++.exe'
$windres = Join-Path $Toolchain 'windres.exe'
if (-not (Test-Path $cc)) { throw "g++ not found at $cc" }
if (-not (Test-Path $windres)) { throw "windres not found at $windres" }

New-Item -ItemType Directory -Force -Path obj | Out-Null

$flags = @('-std=c++17', '-O2', '-UNDEBUG', '-ffunction-sections', '-fdata-sections', '-Isrc')
$objs = @()
foreach ($n in @('audio', 'core', 'game', 'maps', 'progression', 'retrographics', 'enemies', 'race')) {
    $o = "obj/ki_$n.o"
    & $cc @flags -c "src/$n.cpp" -o $o
    if ($LASTEXITCODE) { throw "Compilation failed: $n" }
    $objs += $o
}

Push-Location resources
try {
    & $windres -i ki-icon.rc -O coff -o '..\obj\ki_icon.res.o'
    if ($LASTEXITCODE) { throw 'icon resource failed' }
} finally { Pop-Location }
$objs += 'obj/ki_icon.res.o'

$libs = @('-luser32', '-lgdi32', '-lshell32', '-lwinmm', '-lole32', '-ldinput8', '-ldxguid', '-lws2_32', '-lbcrypt', '-lcomdlg32', '-lmfuuid')

& $cc @flags '-DKI_RELEASE_BINARY' '-static' '-municode' '-Wl,--subsystem,windows,--gc-sections' 'src/main.cpp' @objs '-o' 'Quest of Ki.exe' @libs
if ($LASTEXITCODE) { throw 'link failed' }

Get-FileHash 'Quest of Ki.exe'
Write-Host "Built: Quest of Ki.exe"
