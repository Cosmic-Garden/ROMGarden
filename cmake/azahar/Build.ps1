# SPDX-License-Identifier: GPL-3.0-only
# Run in a fresh, short, non-personal working directory in x64 Developer PowerShell.
[CmdletBinding(DefaultParameterSetName='Upstream')]
param(
    [Parameter(Mandatory,ParameterSetName='Upstream')][string]$Archive,
    [Parameter(Mandatory,ParameterSetName='Rebuild')][string]$SourceBundle,
    [Parameter(ParameterSetName='Upstream')][switch]$PrepareOnly,
    [ValidateRange(1,64)][int]$Jobs = 4
)
$ErrorActionPreference = 'Stop'
if ((Test-Path core) -or (Test-Path out)) { throw 'Use an empty build directory.' }
if ($Archive) {
    & "$PSScriptRoot/Prepare.ps1" $Archive ./core
    $sources = (Get-Content inputs.txt -Encoding UTF8) -replace '^[^/]+/', 'core/'
    $sources += 'core/src/network/offline.cpp'
    [IO.File]::WriteAllLines("$PWD/sources.txt", [string[]]$sources, [Text.UTF8Encoding]::new($false))
    Write-Host 'Archiving patched core sources'
    & "$env:SystemRoot/System32/tar.exe" -czf source.tar.gz -T sources.txt
    if ($LASTEXITCODE) { throw 'Failed to archive corresponding source.' }
    if ($PrepareOnly) { return }
} else {
    & "$env:SystemRoot/System32/tar.exe" -xf $SourceBundle
    if ($LASTEXITCODE) { throw 'Failed to unpack corresponding source.' }
}
$ninja = (Get-Command ninja.exe).Source
cmake.exe -S core -B out -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_BUILD_TYPE=Release -DENABLE_LIBRETRO=ON -DENABLE_VULKAN=OFF -DENABLE_BUILTIN_KEYBLOB=OFF -DENABLE_LTO=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF -DENABLE_TESTS=OFF -DCLANG_FORMAT=unused "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL -DFETCHCONTENT_FULLY_DISCONNECTED=ON
if ($LASTEXITCODE) { throw 'Azahar configuration failed.' }
& $ninja -C out -j $Jobs azahar_libretro
if ($LASTEXITCODE) { throw 'Azahar compilation failed.' }
& "$PSScriptRoot/Verify.ps1" ./out/bin/Release/azahar_libretro.dll
