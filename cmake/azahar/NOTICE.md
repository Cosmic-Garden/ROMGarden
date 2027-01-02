# ROMGarden offline Azahar build

Based on Azahar 2127.1.1 (5f885223e336d9059835cc37255a3999f7dcb042).
Copyright Citra Emulator Project, Azahar Emulator Project and contributors.
Modified by ROMGarden contributors on 2027-01-02 for Windows x64.
This is an independent build. The DLL is provided under GNU GPL version 3,
without warranty. The launcher's noncommercial terms do not apply to this
core, the 3DS Player or their GPL source.

The patch removes remote storage, rooms, guest socket and HTTP services,
network input and downloading. It uses Windows system randomness, reports
disconnected status and omits built-in keys and replacement system archives.
The core version is 2127.1.1-rg-offline1. Save states are version specific.

## Rebuilding from the preview

In x64 Developer PowerShell with Visual Studio C++ tools, CMake and Ninja on
PATH, start in the preview directory. Use a **fresh** short build path.

~~~powershell
$preview = $PWD.Path
New-Item -ItemType Directory C:\rg-rebuild | Set-Location
& "$preview/PlayerSource/cmake/azahar/Build.ps1" -SourceBundle "$preview/CoreSource/azahar/source.tar.gz"
~~~

The archive already contains the modified sources and vendored build
dependencies. No upstream download or second patch application is needed.
To modify or relink, edit the extracted core tree and run
`ninja -C out azahar_libretro`. The DLL is in out/bin/Release.
The PlayerSource CMake project builds the separate host with target
`azahar_probe` (rename the executable to ROMGarden.3DS.exe).
See PlayerSource/cmake/azahar for the changes and preparation scripts.

## Component notices

Code from FAAD2 is copyright (c) Nero AG, www.nero.com

The files alongside this notice in Licenses/Azahar preserve upstream terms.
The source archive retains component copyright headers. Original grants
continue to apply to the individual components.

- Azahar and Citra (GPL, see LICENSE.txt and misc-licenses-gplv2.txt),
  FAAD2 (GPL v2 or later), SoundTouch (LGPL v2.1 or later, full source
  supplied for modification and relinking).
- Dynarmic (ISC), mcl, robin-map, Zydis, Zycore, fmt, Teakra, microtar
  and Libretro API (permissive licenses, see individual files).
- Boost, Crypto++ including CRYPTOGAMS, dds-ktx, xbyak, nihstro, inih,
  LodePNG, xxHash and Zstandard (BSD option for Zstandard).
- glad generated loader and Khronos platform header, MicroProfile
  (public domain), nlohmann/json 3.11.2 (MIT, copyright 2013-2022
  Niels Lohmann, see the MIT terms in Licenses/json.txt).
- Windows platform and Visual C++ runtime libraries are external prerequisites.
