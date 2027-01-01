# SPDX-License-Identifier: GPL-3.0-only
# Local developer preview only. Run after building the azahar_probe target.
param([Parameter(Mandatory)][ValidatePattern('^\d{3}$')][string]$Number)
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
$archive = Join-Path $cache 'azahar-libretro-windows-x86_64-2127.1.1.zip'
if (!(Test-Path -LiteralPath $archive)) {
    Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/azahar-emu/azahar/releases/download/2127.1.1/azahar-libretro-windows-x86_64-2127.1.1.zip" -OutFile $archive
}
if ((Get-FileHash -LiteralPath $archive).Hash -ne '54837abdc6c884df35aa1c0d1e225b257e168b5c278e3fbf4dbc52e8a0bc4ecd') {
    throw 'Unexpected Azahar download.'
}
$stage = Join-Path $cache ([guid]::NewGuid().ToString('N'))
Expand-Archive -LiteralPath $archive -DestinationPath $stage
$dll = Join-Path $stage 'azahar_libretro.dll'
if ((Get-FileHash -LiteralPath $dll).Hash -ne '14cc293cc87ae70a0246338c36e6558c4a3709cd034e8bdbbbff19dc0c7dc9d3') {
    throw 'Unexpected Azahar core.'
}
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
[IO.Directory]::CreateDirectory($builds) | Out-Null
New-Item -ItemType Directory -Path $destination | Out-Null
Copy-Item -LiteralPath $exe,$dll,"$stage/SDL3.dll" -Destination $destination
Write-Host "Local preview ready in $destination"
