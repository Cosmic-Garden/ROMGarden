# Nintendo 3DS local preview

The v1.3.0 development branch has a separate Windows x64 preview for testing
[Azahar 2127.1.1](https://github.com/azahar-emu/azahar/releases/tag/2127.1.1).
Regular ROMGarden downloads still support GB, GBC, GBA and DS only.
The preview is for local evaluation. Keep it separate from existing games and progress.

After configuring the build using the [Windows build guide](BUILDING.md), choose an unused three-digit number.

```powershell
cmake --build build --config Release
cmake --build build --config Release --target azahar_probe
cpack --config build/CPackConfig.cmake -C Release -B build/portable-3ds
powershell -NoProfile -File tests/azahar.ps1 -Number 021 -ArchiveDirectory build/portable-3ds
```

The script verifies the pinned core download and runs a generated silent homebrew
loop for 30 frames twice, exiting fully between runs. It checks virtual controls,
focus loss, touch coordinates and reuse of the Azahar configuration path.
With an archive directory it also verifies the portable ZIP and tests the library
with a temporary game, including two launches, play history and Recycle Bin restore.
This does not verify in-game saves. Replace 021 with an unused number when rebuilding.

### Import through the preview library

Open **ROMGarden.exe** in the new preview folder. Choose **+ > Import ROM**,
or drop a local .3dsx homebrew file or decrypted .cci or .3ds cartridge image.
The import checks the header, copies the game and verifies its checksum. Allow
space for the full copy. Compatibility is checked when the game starts.
Select **3DS** in the platform filter and choose **Play (3DS preview)**.

Each managed copy has its own Azahar folder inside its library entry. Back up
the entire entry with the game closed. Restoring from the Recycle Bin keeps
this folder. Permanent deletion removes it. Standalone **ROMGarden.3DS.exe**
uses a separate profile for external files. ZIPs, CIA packages, updates,
patching and mod folders are not supported in the 3DS preview.

| Action | Keyboard or mouse | Controller |
| --- | --- | --- |
| Circle Pad | I / J / K / L | Left stick |
| C-stick | T / F / G / H | Right stick |
| D-pad | Arrow keys | D-pad |
| A / B / X / Y | Z / X / C / V | Face buttons using the detected controller layout |
| L / R | A / S | Shoulder buttons |
| ZL / ZR | Q / W | Left and right triggers |
| Start / Select | Enter / Backspace | Start and Select equivalents |
| Touch | Click the lower screen | Use the mouse |
| Exit | Esc | Use the keyboard |

### First game test

1. Open the unmodified base game. Check both screens and listen for audio.
2. Try the controls, including the edges of the touch screen. Switch away from the window and check that input stops.
3. Save in-game somewhere recognizable. Exit with Esc and reopen the same game from the same preview folder.
4. Choose Continue and confirm the location. In the library, check Play history for both sessions.

The preview uses software rendering. Audio, controls, game compatibility,
save persistence and offline operation still need full playtesting. There is no
3DS settings overlay, profile switching or save state UI yet.
