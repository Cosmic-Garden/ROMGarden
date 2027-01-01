# SPDX-License-Identifier: GPL-3.0-only
param([Parameter(Mandatory)][string]$Archive, [Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
if ((Get-FileHash -LiteralPath $Archive).Hash -ne 'ec69549178fe097c26f9a9146f57585ae0134e57f9f3d7ccb2309168d2d6659e') {
    throw 'Expected Azahar 2127.1.1 unified source.'
}
if (Test-Path $Destination) { throw 'Use a fresh source directory.' }
$dir = New-Item -ItemType Directory -Path $Destination
$inputs = @(
    'CMakeLists.txt$', 'GIT-(TAG|COMMIT)$', 'LICENSE.txt$', 'README.md$', 'CMakeModules/', 'misc/licenses/',
    'dist/compatibility_list/compatibility_list.qrc$', 'src/CMakeLists.txt$', 'src/(audio_core|citra_libretro|core|common|input_common|network|video_core)/',
    'externals/(CMakeLists.txt|open_source_archives/CMakeLists.txt)$', 'externals/libretro-common/libretro-common/include/',
    'externals/(boost|cmake-modules|cryptopp|dds-ktx|dynarmic|faad2|fmt|getopt|glad|inih|json|lodepng|microprofile|microtar|nihstro|soundtouch|teakra|xbyak|xxHash|zstd)/'
) -join '|'
$list = Join-Path $dir.Parent.FullName 'inputs.txt'
Write-Host 'Listing verified archive'
$files = @(& "$env:SystemRoot/System32/tar.exe" -tf $Archive) -match "^azahar-unified-source-2127\.1\.1/($inputs)" -notmatch '/zydis/subprojects$|/cli-tests/bin/(unzstd|zstdcat)$|/default_keys\.h$|\.(png|ico|pdf|jar|gz|dll|exe|lib|so|dylib|zip|bin|rom|3ds|cia|sav|pdb|mp3|wav|ogg)$|/\.git/'
if ($LASTEXITCODE -or !$files.Count) { throw 'Cannot enumerate source.' }
[IO.File]::WriteAllLines($list, [string[]]$files, [Text.UTF8Encoding]::new($false))
Write-Host "Extracting $($files.Count) source files"
& "$env:SystemRoot/System32/tar.exe" -xf $Archive -C $dir.FullName --strip-components 1 -T $list
if ($LASTEXITCODE) { throw 'Source extraction failed.' }
$old = $env:GIT_CEILING_DIRECTORIES
try {
    $env:GIT_CEILING_DIRECTORIES = $dir.Parent.FullName
    Write-Host 'Applying offline patch'
    git -C $dir.FullName apply --no-index --whitespace=nowarn "$PSScriptRoot/offline.patch"
    if ($LASTEXITCODE) { throw 'Azahar patch failed.' }
} finally { $env:GIT_CEILING_DIRECTORIES = $old }
Copy-Item "$PSScriptRoot/offline.cpp" "$dir/src/network/"
if (!(Select-String 'rg-offline1' "$dir/src/citra_libretro/environment.cpp" -Quiet)) { throw 'Patch missing.' }
