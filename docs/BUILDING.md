# Building ROMGarden on Windows

Run the commands from the repository root. Use a clean install destination so you keep personal games and saves separate.

## Build and test

Use Windows x64, Git, Visual Studio 2022 or 2026 C++ tools with the Windows SDK and CMake 3.24 or newer. Run from a Developer PowerShell with CMake on PATH. The SDK script downloads and verifies Qt 6.8.3 into build-qt. Run it once per checkout. Configuration downloads checksum-pinned SDL 3.2.28, mGBA 0.10.5, melonDS DS 1.4.0 with its source dependencies and nlohmann/json 3.11.3 archives into the build tree. The first build downloads and verifies w64devkit 2.12.1 under build/tools and compiles the DS core locally. It leaves the system PATH unchanged. Gameplay needs no network connection.

```powershell
cmake -P cmake/QtSdk.cmake
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix dist
powershell -NoProfile -File tests/portable.ps1 dist
```

Use a clean install destination for packaging. If dist contains personal files, substitute a fresh folder such as build/package in both commands. The portable check rejects user data, removes SDK search paths for the test process and exercises both applications. The Player runs generated GB, GBC and GBA programs, checks audio and video, and verifies SRAM across separate processes. It also checks missing cores, invalid content, profile locking and incompatible saves. Run `powershell -NoProfile -File tests/smoke.ps1 dist -Desktop` for a separate check with desktop SDL drivers and hidden windows.

To package a candidate, use a fresh output directory and a new extraction path. CPack stages the install independently of any personal dist folder.

```powershell
cpack --config build/CPackConfig.cmake -C Release -B build/portable
powershell -NoProfile -File tests/unpack.ps1 build/portable build/verify -CoreBuild build/ds
powershell -NoProfile -File tests/portable.ps1 build/verify
```

For the offline playtest, extract the artifact on a clean Windows x64 system without developer tools and disconnect networking. Start the library, import a local test game, save in-game, exit and relaunch. Check Quick and a numbered state slot, including cancellation and overwrite. On a spare profile, back up an in-game save, advance and restore the backup. Check audio and frame pacing at normal speed and during fast-forward. Keep ROMs and saves local. Record the Windows version and any missing dependencies or failures.

Use a dedicated version branch and review its draft PR before merging.

## License

The **ROMGarden launcher** (`ROMGarden.exe`) is source-available for personal noncommercial use. Commercial use or redistribution of the launcher requires prior written permission under the [ROMGarden Noncommercial License](../LICENSE.txt).

The **standalone Player** (`ROMGarden.Player.exe`) is [GPLv3-only](../PLAYER-LICENSE.txt). You can modify, redistribute and sell the Player under the [GPL](../licenses/GPL-3.0-only.txt). The portable archive includes its matching source in `PlayerSource/`. To build just the Player from this repository, configure with `-DROMGARDEN_BUILD_LAUNCHER=OFF`. The two shared headers are dual-licensed. Bundled dependencies retain their [own licenses](../THIRD_PARTY.md).
