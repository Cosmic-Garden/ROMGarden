# SPDX-License-Identifier: GPL-3.0-only
param([Parameter(Mandatory)][string]$Build, [Parameter(Mandatory)][string]$Preview,
      [string]$Dumpbin = 'dumpbin.exe')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$source = New-Item -ItemType Directory "$Preview/CoreSource/azahar"
$licenses = New-Item -ItemType Directory "$Preview/Licenses/Azahar"
$tools = New-Item -ItemType Directory "$Preview/PlayerSource/cmake/azahar"
$tests = "$Preview/PlayerSource/tests"
[IO.Directory]::CreateDirectory($tests) | Out-Null
foreach ($item in 'Build.ps1','LocalData.ps1','Prepare.ps1','source.py','Verify.ps1','Stage.ps1','offline.patch','offline.cpp') {
    Copy-Item -LiteralPath "$PSScriptRoot/$item" $tools
}
foreach ($item in 'azahar.cpp','azahar_menu.hpp','azahar_gl.hpp','azahar_layout.hpp','azahar.ps1','carry_library.py','unpack.ps1','notices.ps1','offline3ds.ps1') {
    Copy-Item -LiteralPath "$root/tests/$item" $tests
}
Copy-Item -LiteralPath "$Build/source.tar.gz" $source
Copy-Item -LiteralPath "$PSScriptRoot/NOTICE.md" $licenses
Copy-Item -LiteralPath "$PSScriptRoot/NOTICE.md" $tools
$notices = @(
    'LICENSE.txt','misc/licenses/gplv2.txt','externals/boost/LICENSE_1_0.txt','externals/cryptopp/LICENSE',
    'externals/dds-ktx/LICENSE','externals/dynarmic/LICENSE.txt','externals/faad2/faad2/COPYING',
    'externals/faad2/faad2/README','externals/fmt/LICENSE','externals/inih/inih/LICENSE.txt',
    'externals/lodepng/lodepng/LICENSE','externals/microtar/LICENSE','externals/nihstro/license.txt',
    'externals/soundtouch/COPYING.TXT','externals/teakra/LICENSE','externals/xbyak/COPYRIGHT',
    'externals/xxHash/LICENSE','externals/zstd/LICENSE','externals/glad/include/KHR/khrplatform.h',
    'externals/libretro-common/libretro-common/include/libretro.h','externals/microprofile/microprofile.h'
)
foreach ($dep in 'mcl','robin-map','zydis','zydis/dependencies/zycore','zycore','fmt') {
    $notices += "externals/dynarmic/externals/$dep/LICENSE"
}
$notices += 'externals/dynarmic/externals/xbyak/COPYRIGHT'
foreach ($item in $notices) {
    $name = $item.Replace('/','-')
    Copy-Item -LiteralPath "$Build/core/$item" "$licenses/$name"
    if (!(Get-Item "$licenses/$name").Length) { throw "Empty license $item" }
}
& "$PSScriptRoot/Verify.ps1" "$Preview/azahar_libretro.dll" $Dumpbin
foreach ($pair in @(
    @('out/bin/Release/azahar_libretro.dll','azahar_libretro.dll'),
    @('source.tar.gz','CoreSource/azahar/source.tar.gz')
)) {
    if ((Get-FileHash "$Build/$($pair[0])").Hash -ne (Get-FileHash "$Preview/$($pair[1])").Hash) {
        throw 'Staged core or source differs from build.'
    }
}
& "$root/tests/notices.ps1" $Preview -AzaharPreview
