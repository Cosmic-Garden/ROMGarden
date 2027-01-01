# SPDX-License-Identifier: GPL-3.0-only
# Local developer preview only. Run after building the azahar_probe target.
param([Parameter(Mandatory)][ValidatePattern('^\d{3}$')][string]$Number, [Parameter(Mandatory)][string]$ArchiveDirectory,
      [Parameter(Mandatory)][string]$CoreBuild, [string]$LocalDataArchive, [string]$Dumpbin = 'dumpbin.exe')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path $PSScriptRoot -Parent
$cache = Join-Path $root 'build/3ds-probe'
$builds = Join-Path $root 'Builds'
$destination = Join-Path $builds "$Number - v1.3.0 3DS Preview"
if (Get-ChildItem -LiteralPath $builds -Filter "$Number -*" -ErrorAction SilentlyContinue) {
    throw 'Build number already used. Choose a new number.'
}
[IO.Directory]::CreateDirectory($cache) | Out-Null
$stage = Join-Path $cache ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
$dll = Join-Path $stage 'azahar_libretro.dll'
Copy-Item -LiteralPath "$CoreBuild/out/bin/Release/azahar_libretro.dll" -Destination $dll
& "$root/cmake/azahar/Verify.ps1" $dll $Dumpbin
$exe = Join-Path $stage 'ROMGarden.3DS.exe'
Copy-Item -LiteralPath "$root/build/Release/azahar_probe.exe" -Destination $exe
Copy-Item -LiteralPath "$root/build/Release/SDL3.dll" -Destination $stage
foreach ($run in 1,2) {
    $test = Start-Process -FilePath $exe -ArgumentList '--smoke' -WorkingDirectory $stage -WindowStyle Hidden -PassThru -RedirectStandardOutput "$stage/result-$run.txt" -RedirectStandardError "$stage/error-$run.txt"
    # Retain the process handle so Windows PowerShell can read the exit code.
    $null = $test.Handle
    if (!$test.WaitForExit(30000)) { $test.Kill(); throw 'Azahar test timed out.' }
    $test.WaitForExit()
    Get-Content -LiteralPath "$stage/result-$run.txt","$stage/error-$run.txt"
    if ($test.ExitCode -ne 0) { throw 'Azahar test failed.' }
    # The homebrew loop does not write a game save. Check the core's own storage.
    $config = @(Get-ChildItem -LiteralPath "$stage/profile/Azahar/nand" -Recurse -File -Filter config)
    if ($config.Count -ne 1 -or !$config[0].Length) { throw 'Missing Azahar profile configuration.' }
    if ($run -eq 1) { $first = $config[0].FullName }
    elseif ($config[0].FullName -ne $first) { throw 'Azahar profile changed after restart.' }
}
$preview = Join-Path $stage 'library'
& {
    & "$PSScriptRoot/unpack.ps1" $ArchiveDirectory $preview
    Copy-Item -LiteralPath $exe,$dll -Destination $preview
    $savedPlatform = $env:QT_QPA_PLATFORM
    $savedBackend = $env:QT_QUICK_BACKEND
    $savedFonts = $env:QT_QPA_FONTDIR
    try {
        $env:QT_QPA_PLATFORM = 'offscreen'
        $env:QT_QUICK_BACKEND = 'software'
        $env:QT_QPA_FONTDIR = "$env:SystemRoot/Fonts"
        $launcher = Start-Process -FilePath "$preview/ROMGarden.exe" -ArgumentList '--smoke','--library-3ds','--preview' -WorkingDirectory $stage -WindowStyle Hidden -PassThru -RedirectStandardOutput "$stage/launcher.txt" -RedirectStandardError "$stage/launcher-error.txt"
        $null = $launcher.Handle
        if (!$launcher.WaitForExit(90000)) { $launcher.Kill(); throw '3DS library test timed out.' }
        $launcher.WaitForExit()
        Get-Content -LiteralPath "$stage/launcher.txt","$stage/launcher-error.txt"
        if ($launcher.ExitCode -ne 0) { throw "3DS library test failed ($($launcher.ExitCode))." }
    } finally {
        $env:QT_QPA_PLATFORM = $savedPlatform
        $env:QT_QUICK_BACKEND = $savedBackend
        $env:QT_QPA_FONTDIR = $savedFonts
    }
    Write-Host '3DS library import, two launches, history, removal and restore passed.'
}
& "$root/cmake/azahar/Stage.ps1" $CoreBuild $preview $Dumpbin
if ($LocalDataArchive) { & "$root/cmake/azahar/LocalData.ps1" $LocalDataArchive $preview }
[IO.Directory]::CreateDirectory($builds) | Out-Null
[IO.Directory]::Move($preview,$destination)
if (!$env:CI -and (Test-Path -LiteralPath "$builds/.carry-library")) {
    if (Get-Process -Name "ROMGarden*" -ErrorAction SilentlyContinue) {
        throw "Close ROMGarden before copying local games. The fresh preview is still empty."
    }
    python "$PSScriptRoot/carry_library.py" $destination --previous
    if ($LASTEXITCODE) { throw "Local library copy failed. The previous library is unchanged." }
}
Write-Host "Local preview ready in $destination"
