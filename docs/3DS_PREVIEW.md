# Nintendo 3DS local preview

The v1.3.0 development branch has a separate Windows x64 preview for testing
[Azahar 2127.1.1](https://github.com/azahar-emu/azahar/releases/tag/2127.1.1).
Regular ROMGarden downloads still support GB, GBC, GBA and DS only.
The preview is for local evaluation. Keep it separate from existing games and progress.

After configuring the build using the [Windows build guide](BUILDING.md), choose an unused three-digit number.

```powershell
cmake --build build --config Release --target azahar_probe
powershell -NoProfile -File tests/azahar.ps1 -Number 013
```

The script verifies the pinned core download and runs a generated silent homebrew
loop for 30 frames before creating a numbered preview under Builds. Open
**ROMGarden.3DS.exe** and select local .3dsx homebrew or a decrypted .cci or
.3ds cartridge image. Only homebrew startup has been tested. Try a base game
first. Mod folders and ZIP archives cannot be opened by the preview.

Use I/J/K/L or the left stick for the Circle Pad, arrows for the D-pad,
Z/X/C/V for A/B/X/Y, A/S for L/R, Enter for Start and Backspace for Select.
Click the lower screen for touch. Esc closes the preview. It uses software
rendering and a separate local profile folder. Audio, controls, game compatibility,
save persistence and offline operation still need full playtesting. There is no
library integration, settings overlay, profile switching or save state UI yet.
