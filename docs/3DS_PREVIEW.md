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
powershell -NoProfile -File tests/azahar.ps1 -Number 023 -ArchiveDirectory build/portable-3ds
```

The script verifies the pinned core download and runs a generated silent homebrew
loop for 30 frames twice, exiting fully between runs. It checks virtual controls,
focus loss, touch coordinates and reuse of the Azahar configuration path.
With an archive directory it also verifies the portable ZIP and tests the library
with a temporary game, including two launches, play history and Recycle Bin restore.
This does not verify in-game saves. Replace 023 with an unused number when rebuilding.

### Import through the preview library

Open **ROMGarden.exe** in the new preview folder. Choose **+ > Import ROM**,
or drop a local .3dsx homebrew file or decrypted .cci or .3ds cartridge image.
The import checks the header, copies the game and verifies its checksum. Allow
space for the full copy. Compatibility is checked when the game starts.
Select **3DS** in the platform filter and choose **Play (3DS preview)**.
The library stops accepting input while the game starts and transfers focus
to the 3DS window. With **Hide library when playing** enabled and the Windows
tray available, it hides after the first frame. If startup fails, the library
accepts input again.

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
| Settings and controls | F1 | Tap touchpad or press both centre buttons together |
| Fast-forward | Space | Click left stick |
| Exit confirmation | Esc | Hold the settings shortcut for two seconds |

The startup hint follows the input used to launch the game. Move the mouse,
press a key or use a controller during the first five seconds to switch hints.

On DualSense, Cross is A, Circle is B, Triangle is X and Square is Y.
Options is Start and Create is Select. The pause menu shows both sets of
bindings. Use the arrow keys, D-pad or left stick to navigate, or click a row.
Left and right adjust volume or fast-forward speed. Select Volume to mute.
Display switches between a window and borderless fullscreen. Returning to
play saves these preferences to Config/3ds.json. Gameplay pauses on focus loss.

OpenGL 4.3 is preferred. If context creation fails, the preview falls back
to software rendering, which can be much slower. The menu names the active
renderer. For diagnosis, placing a file named software.txt next to the 3DS
executable forces software rendering until the file is removed.

### First game test

1. Open the unmodified base game. Check both screens and listen for audio.
2. Try the controls, including the edges of the touch screen. Switch away from the window and check that input stops.
3. Save in-game somewhere recognizable. Exit with Esc and reopen the same game from the same preview folder.
4. Choose Continue and confirm the location. In the library, check Play history for both sessions.

### Customize the preview

- Select **Layout** with Cross or Enter to preview the paused game. Left and Right cycle layouts, Up and Down swap screens. Normal windows resize to fit. Cross or Enter applies the preview. Circle or Esc restores the previous layout and window size. F1 discards the preview and resumes play. Touch follows the lower screen.
- **Fast-forward** skips intermediate display updates and adjusts accelerated audio to the speed the machine can sustain. Requested speeds are upper limits.
- **Controls** lets you choose the keyboard or controller column with Left and Right. Select an action and press the new key, button or trigger. Assignments swap when already in use. Stick axes stay fixed. Esc cancels capture.
- For imported games, open **Saves and profiles** directly below **Resume**. Each profile starts on Slot 1 and remembers the last successful save or load. Browsing slots leaves that preference alone. Use Left and Right on State slot or click the arrows. Quick sits between Slot 9 and Slot 1. Confirm Save or Load on its own row. A successful load resumes gameplay. States depend on the core version. Keep regular in-game saves too.
- **Switch profile** selects one of nine profiles with Left and Right. Confirm to restart the game. Save first. Continue uses the selected profile's in-game save. Load state restores a snapshot separately. **Rename current** uses keyboard text entry.

Profile 1 keeps the existing Azahar folder. Profiles 2 through 9 have their own copies of the emulated storage under P2 through P9. Back up the entire game entry with the game closed. Profile duplication and deletion are unavailable here.

DualSense input, fast-forward audio, layout previews and in-game Continue
passed local playtesting. The 3DS player ran with network access denied.
The normal build still permits network calls. See the [offline and
redistribution review](3DS_AUDIT.md) before considering distribution.
