# Assemble only from a verified clean base, never from a local playable build.
param([Parameter(Mandatory)][string]$Base, [Parameter(Mandatory)][string]$CoreBuild,
      [Parameter(Mandatory)][string]$Output, [string]$Dumpbin='dumpbin.exe')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$dir = New-Item -ItemType Directory -Path $Output
$stage = Join-Path $dir.FullName 'stage'
& "$PSScriptRoot/unpack.ps1" $Base $stage
Copy-Item "$root/build/Release/azahar_probe.exe" "$stage/ROMGarden.3DS.exe"
Copy-Item "$CoreBuild/out/bin/Release/azahar_libretro.dll" $stage
Copy-Item "$root/docs/3DS_SETUP.txt" $stage
& "$root/cmake/azahar/Stage.ps1" $CoreBuild $stage $Dumpbin
foreach ($name in 'Library','Removed','Local3DS','Data','Config','profile') {
    if (Test-Path "$stage/$name") { throw "Private folder in staging: $name" }
}
$zip = Join-Path $dir.FullName (Get-ChildItem $Base -File -Filter '*.zip').Name
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage,$zip)
$hash = (Get-FileHash $zip).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$zip.sha256","$hash  $(Split-Path $zip -Leaf)" + [char]10,[Text.Encoding]::ASCII)
