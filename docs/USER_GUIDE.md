# ROMGarden user guide

[Download](https://github.com/Cosmic-Garden/ROMGarden/releases/latest) | [Controllers](#controllers-in-v122) | [Library](#browse-the-library) | [Import and patch](#import-and-manage-a-game) | [Controls](#play-a-local-game) | [Settings](#adjust-settings) | [Saves](#profiles-states-and-recovery) | [Nintendo DS](#nintendo-ds) | [Nintendo 3DS](3DS_PREVIEW.md)

## Setup and upgrades

Extract the ZIP to a writable folder and open **ROMGarden.exe**. Supply your own games. For 3DS cartridges in v1.3.0, [prepare the local resources](3DS_SETUP.txt) before playing. Keep the Local3DS folder when upgrading.

The launcher requires the [Microsoft Visual C++ v14 x64 Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist). If Windows reports a missing MSVCP140 or VCRUNTIME140 DLL, install the [official x64 package](https://aka.ms/vc14/vc_redist.x64.exe) once. ROMGarden itself runs offline. Keep the license and source folders with the download.

To verify the download, save the matching .sha256 file from the same release. In PowerShell, run `Get-FileHash .\ROMGarden-v1.3.0-Windows-x64.zip -Algorithm SHA256` with your ZIP filename and compare the result with the checksum. The launcher and standard Player show their version in Windows Properties under Details.

For an upgrade, close both apps and back up the entire old folder. Extract the new ZIP over a copy of that folder. Verify your library, profiles and in-game saves before relying on the new copy. Keep the original folder for rollback. See [Quick start](../QUICKSTART.txt).

## Controllers in v1.2.2

ROMGarden detects the first connected SDL gamepad. To switch controllers, disconnect the current one. If a game pauses, reconnect and resume with the new controller or use the keyboard. The game itself may still show the original console's button names.

| Action | PlayStation with touchpad | Xbox | Nintendo Switch Pro |
| --- | --- | --- | --- |
| Confirm / back | Cross / Circle | A / B | A / B |
| Library platform / view | Square / Triangle | X / Y | Y / X |
| Library import / sort | L2 / R2 | LT / RT | ZL / ZR |
| Favourite / refresh | Create / Options | View / Menu | Minus / Plus |
| Change tabs | L1 / R1 | LB / RB | L / R |
| Player settings | Click touchpad | View + Menu | Minus + Plus |
| Fast-forward / screenshot | L3 / R3 | Press left / right stick | Press left / right stick |

**Without a touchpad**, press the two small centre buttons together. On Xbox, View has overlapping rectangles and Menu has three lines. On Nintendo, use the minus and plus buttons. Generic controllers use Back and Start. Press both within 120 ms of each other. Release quickly to open Settings in a game. In the v1.3.0 preview, hold for two seconds to request game exit or close the library. Pressing just one still performs its normal action after a short delay. On PlayStation, use the touchpad for the same actions.

**Wrong prompts?** Right-click the ROMGarden tray icon and choose **Controller layout**. Select Auto, PlayStation, Xbox, Nintendo or Generic. The choice applies to the library and the next game or controller connection. It changes the layout, not the physical availability of a touchpad. The setting is stored in `Config/controller.txt`. If your device lacks a required button, use F1 or Esc on the keyboard.

**Custom bindings** are saved separately for each layout under **Settings > Gamepad**. Earlier bindings are kept in the PlayStation layout. Nintendo uses A on the right and B at the bottom. Xbox uses A at the bottom and B on the right. Keyboard bindings remain shared across layouts.

## Browse the library

In v1.2.9, the five buttons above the library open Import (+), Screenshots, the Recycle Bin, Refresh and Library settings, from left to right. Hover over an icon for its shortcut. An underline identifies the current tab. Games without covers use the framed sprout. Drag the scrollbar to browse longer libraries, collections, play history or the Recycle Bin. If a search returns no games, clear the search or check the platform filter.

Select a game to see its cover, playtime and last played date beside the action menu. Choose Play history for individual sessions. Library prompts follow your theme, and file pickers use Windows settings.

### Themes

Click the sliders at the top right or press **F1** in the library. With a controller, press Up from the first row of games and confirm. In a collection, press Up again from the folder controls.

Select **Greenhouse at Dusk** (default), **Moonlit Orchard** or **Autumn Lanterns** to preview the colours and banner. Use Left and Right to compare. **Apply** or Enter saves the choice. **Cancel** or Esc restores the previous theme. The Player reads the saved theme on launch, including from a desktop shortcut. Restart an open game to see a new theme. Keep `Config/theme.txt` when moving your settings.

Open **ROMGarden.exe** in the extracted folder. Opening it again restores and focuses the existing library window for that folder. The browser finds loose GB, GBC, GBA and NDS files beside it. Use **Refresh library** after adding or moving files. This rescans the local files and rebuilds the search database. For a cover, place a matching PNG or JPEG beside the ROM, such as `Orchard.png` beside `Orchard.gba`. The sprout appears when artwork is missing or unreadable. Use the adjacent grid and list icons to change views. The browser reads files locally without moving ROMs or changing saves. Click a card for details or its star to toggle a favourite. Choose **Play** to start a separate Player with the last selected profile. With a game highlighted, press **Enter** twice on the keyboard or **Cross** twice on DualSense to open details and choose Play.

**Sorting**

Choose **All games**, **Favourites** or a collection, then open Sort with **T** on the keyboard or **R2** on DualSense. **Recently played** is the default. It puts the latest play or addition first, including games you have yet to play. For additions, ROMGarden uses the creation date of the game folder or loose ROM file. Choose **Title A–Z** or **Title Z–A** for alphabetical order. Both views share the last choice, saved in `Config/library.json`.

| Library action | Keyboard | DualSense |
| --- | --- | --- |
| Navigate | Arrow keys | D-pad or left stick |
| Open details / go back | Enter / Esc | Cross / Circle |
| Switch tabs | Q / E | L1 / R1 |
| Sort games | T | R2 on touchpad controllers, or Square then D-pad left or right |
| Toggle favourite | F | Create |
| Switch grid/list view | V | Triangle |
| Previous / next platform | Page Up / Page Down | Square, then D-pad and Cross |
| Open platform dropdown | P | Square |
| Refresh library | F5 | Options |
| Import | I | L2 |
| Open selected game screenshots | S | Press the right stick inward (R3) |
| Open Recycle Bin | B | Press the left stick inward (L3) |
| Exit library | Alt+F4 | Hold the touchpad for two seconds until the ring fills. Release early to cancel. |
| Search titles | / then type, Enter to finish | Use a keyboard |

On a controller, hold a direction on the D-pad or tilt the left stick to scroll. Direction changes take effect without returning the stick to centre. Release held inputs after switching back to the library. Refresh keeps the selected game when it is still listed.

## Playing from the library

Use the camera button beside **Import** to open the selected game's Screenshots folder. The first click creates the folder if necessary.

Look for the sprout and gold star on **ROMGarden.exe** and in the tray. **ROMGarden.Player.exe** has a cartridge icon. Running games and new desktop shortcuts use the custom game icon or a coloured sprout based on the ROM.

Once the first frame arrives, the library hides to the Windows notification area. Click its tray icon or open ROMGarden.exe again to bring it back. You can then start another game. The library returns automatically after the last game it started closes. Games opened directly or through desktop shortcuts run independently.

Right-click the tray icon to change **Hide library when playing** or **Restore after last game**. These choices are saved in Config/library.ini. When the tray is unavailable the library stays visible. Close the library window or choose **Exit library** to leave games running without automatic return.

Play boots normally. Use the Player menu to change profiles or load a state. Opening an in-use profile is blocked. If a game fails to start, check the Player error and refresh the library after correcting missing files.

## Remove a game from the library

Close the game. Open its card, choose **Remove from library**, then **Move to Removed**. Cancel is selected first. Each removal gets a separate folder under **Removed** beside ROMGarden.exe. This frees no disk space.

- For a managed game the entire game folder moves, including saves, states and backups. Its original import source stays in place. Restore the folder containing game.json to **Library**.
- For a loose game the ROM itself moves. Progress stays in **Data**. Restore the ROM beside ROMGarden.exe.

## Recycle Bin

Open the Recycle Bin with the mouse, keyboard or controller.

- **Mouse** — Click the bin icon beside **Refresh library**.
- **Keyboard** — Press **B**.
- **DualSense** — Press the left stick inward (**L3**).

| Action | Keyboard | DualSense |
| --- | --- | --- |
| Choose a game | Up / Down arrow keys | D-pad or left stick up / down |
| Choose an action | Left / Right arrow keys | D-pad or left stick left / right |
| Confirm | Enter | Cross |
| Go back | Esc | Circle |

The bin lists removed games, including entries from v0.7.0. It shows each game's size and the total space used. The short code on each row identifies its subfolder in `Removed`.

- **Restore** returns the entry to its original path and refreshes the library. A conflicting filename or managed game ID blocks restoration. Shortcuts need their original paths to work.
- **Delete permanently** erases one selected entry. For a loose ROM, shared progress stays in Data. For a managed game, all versions, artwork, saves, states and backups in its folder are deleted. Its external import source stays untouched.
- **Empty bin** deletes all listed entries. Unreadable entries are excluded from the list and total. The list uses stored details for managed games. ROMGarden checks their contents before restoring or deleting them. If a check fails, inspect the files in Removed.

Both deletion actions start with Cancel selected. Confirmed deletion bypasses the Windows Recycle Bin and cannot be undone. Nothing expires automatically. Close games first. If a filesystem error interrupts deletion, check Removed for remaining files.

## Import and manage a game

Click **Import**, press **I** on the keyboard or press **L2** on DualSense. Choose **Import ROM**, **Apply patch to a base ROM**, **Scan folder** or **Install 3DS mod**. You can also drop one local file or folder on the library. Folder scans review supported files at the top level individually. Use the keyboard or mouse in file and confirmation dialogs. Cancel stops the remaining scan.

- Import checks the game and copies it into a new folder with a permanent ID. Progress windows show when the launcher is checking or copying a game. You can cancel at the title and confirmation prompts. The new card appears without rescanning other games. Refresh to pick up unrelated changes on disk.
- Import leaves the source untouched. A loose file beside the launcher will still appear as a separate card. Confirm duplicate titles or identical files only when you want another entry. If the Player has matching progress, you can copy it or start fresh. Close the game first.
- Select the **Managed** card and choose **Play**. Use **Show active ROM** to locate the file for direct startup. The managed game has independent profiles, saves and screenshots. Playing the original file still uses the original progress.
- **Rename** edits the library title. **Artwork** manages the cover and game icon. These changes preserve the game ID.
- In v1.3.1, open a managed cartridge and choose **Manage mods → Install 3DS mod**. Switch back with **Restore original**. Each mod has its own progress and shares the cartridge. The Import menu also accepts a decrypted .3ds or .cci file. [Choose the extracted variant folder](3DS_PREVIEW.md#install-a-3ds-mod) containing the matching title ID.
- **Apply patch** on a managed Game Boy or DS card uses its current ROM. To use another base, choose **Import** instead. IPS, BPS, UPS and xDelta are supported. For xDelta, choose a .xdelta, .xdelta3, .vcdiff or .vcd file. The launcher accepts the default VCDIFF code table with raw or LZMA sections. It checks Adler-32 when present. Without a checksum the wrong base can yield an incorrect result. BPS and UPS verify checksums. IPS cannot identify the correct base. Use a trusted patch and match the required base version yourself.
- **Update ROM** accepts a replacement of the same platform. Compare the filename, size and hash before confirming. A matching save size cannot guarantee that a different game revision understands your progress. Keep a separate copy of important files.
- Updates and patches preserve a verified snapshot before switching. Native saves and profile names carry forward, while states remain with their original ROM. An incompatible save size blocks the switch. **Roll back** lets you choose a snapshot by time and ROM hash. It backs up your current progress before restoring the selected version.
- Allow disk space for complete copies. Previous revision directories and backups are retained. Use **Show active ROM** again after switching versions. Shortcuts to inactive versions need recreating. Keep the entire game folder together.

### Existing manual entries

For an optional library entry, create a subfolder like `Library/Orchard` with a `game.json` and files named in it. This example uses fictional names.

```json
{
  "id": "orchard-01",
  "title": "Orchard",
  "rom": "orchard.gba",
  "cover": "cover.png",
  "lastPlayed": "2026-01-01T10:30:00Z"
}
```

Keep IDs unique and stable. Cover (PNG or JPEG) and ISO date are optional. Missing ROMs are flagged. Conflicting IDs are skipped. Loose files use their filename for favourites and the last Player profile selection as a recency estimate. The browser rebuilds `Data/library.db` from local files and `Config/favourites.json` on startup.

## Local artwork

For a managed game, close the Player and open **Artwork** in game details. Click **Cover** on the left or **Icon** on the right. On the keyboard, use the Left and Right arrow keys, then press Enter. On DualSense, use the D-pad, then press Cross. Choose **Change cover** or **Change icon** to pick a PNG or JPEG up to 16 MiB and 32 megapixels in the Windows file dialog.

**Use default** appears on a custom image. Confirm to reset only that preview. Cancel is selected first. Grid and list views both show the cover. Gameplay and new shortcuts use the icon. Each defaults independently to a sprout. Resetting keeps the original file and earlier image copies.

For a loose file called `Orchard.gba`, place `Orchard.icon.png` and an optional `Orchard.png`, `Orchard.jpg` or `Orchard.jpeg` beside it. Refresh the library after changing files. Import copies matching images into the managed folder. Patched imports use the patch filename for matching. No artwork is downloaded.

Existing desktop shortcuts keep their previous icons. To update one, remove only the old shortcut and create it again from the Player.

## Nintendo DS

ROMGarden includes melonDS DS 1.4.0 (`Cores/melondsds_libretro.dll`). If you used the earlier SkyEmu prototype, keep that folder intact. Its states are incompatible and native save sizes may differ. Use a separate copy for testing and verify Continue before relying on a new profile.

Import a local uncompressed **.nds** file, place it beside the executables, or open it directly with the Player. Choose **NDS** in the platform filter. Both 256×192 screens appear vertically by default. With the mouse, click and drag on the lower screen. On DualSense, aim with the right stick and press L2 to touch. Leave L2 unassigned to other actions to use the stylus. DS X and Y default to C and V on the keyboard or Triangle and Square on DualSense. Remap them under Keyboard or Gamepad. The DS Player uses **Config/player-nds.json** to keep your existing bindings intact.

In the v1.3.0 preview select **Layout** or **Swap screens** on the pause screen. Left and Right preview changes on the paused game. Apply with Enter or Cross. Esc or Circle cancels and restores the window. For the screen gap, open **More settings**. In v1.2.9, move one tab right from Saves and scroll to **DS layout**. Choose Vertical (default), Horizontal, Hybrid 2:1, Hybrid 3:1 or Single. Adjust the gap from 0 to 32 pixels in steps of four. Choose **Swap screens** or press **F2** on the keyboard to exchange the screens, including which one is visible in Single. The touch area follows the original lower screen and turns off when hidden. Each game remembers these choices across profiles. Screenshots keep both native screens stacked.

Hold **F3** on the keyboard to simulate blowing into the DS microphone. The Player never opens a real microphone. Existing key bindings take priority over F2 and F3. Under **Saves → Cheat codes**, enter Action Replay lines of 16 hex digits each, separated by newlines or `+`. They run together as one group when enabled for the session. Back up first. Actual code effects and microphone reactions need game-specific testing.

The core uses replacement BIOS code and cartridge-specific save sizes. Save in-game before closing. DS games accept IPS, BPS, UPS and xDelta patches through the library. IPS has a 24-bit offset limit. DSi and multiplayer remain unavailable. Compatibility and fast-forward performance vary by game and computer.

## Play a local game

1. Extract the portable ZIP as described under [Setup and upgrades](#setup-and-upgrades).
2. Drop a local, uncompressed .gb, .gbc, .gba or .nds file onto **ROMGarden.Player.exe**, or pass the file path as its only argument. No games or external firmware are included.
3. Save through the game, then press **Esc** on the keyboard and confirm, or close the game window normally. Reopen the same game and choose Continue.

| Action | Keyboard position | DualSense / SDL gamepad |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| A / B | Z / X | Cross / Circle (south / east) |
| L / R | A / S | L1 / R1 |
| Start / Select | Enter / Backspace | Options / Create |
| Pause and configure | F1 | Touchpad click |
| Take screenshot | F12 | Right-stick click (R3) |
| Fast-forward | Space | L3 (left stick click) |
| Exit during gameplay | Esc | Hold the touchpad for two seconds (v1.3.0 preview) |

## Fast-forward and direct shortcuts

By default, press **Space** on the keyboard or click the left stick (**L3**) on DualSense to toggle fast-forward at 3× speed. Existing settings are preserved. Open **Playback → Fast-forward** to select Hold or Toggle, change bindings, hide the indicator or adjust speed in 0.5× steps from 1.5× to 8×. One step above 8× selects Unlimited. Speed depends on the PC and game. Fast-forward defaults to **Keep pitch** for audible playback. Music and effects play faster together while the Player tries to preserve their pitch. At high speeds some sounds may skip or flutter. Choose **Accelerated** for the original higher-pitched sound or **Muted** for silence. Existing muted settings stay muted. Unlimited always mutes. Toggle mode keeps your selection through Settings, Alt+Tab and minimization. Background pause still applies. Disconnecting the controller cancels fast-forward. In Hold mode, release and press the binding again after using settings.

Change the speed only in **Playback → Fast-forward → Speed**. L1 and R1 keep their game bindings even while L3 is held. Older settings move fast-forward from R2 to L3 if L3 is free. You can reassign R2 afterward.

The **Saves** tab opens over the paused game. **Take screenshot** saves the original game image without the menu in `Data/<ROM SHA-256>/Screenshots`. Choose **Open screenshots folder** to view the files in Explorer. During gameplay, press **F12** on the keyboard or click the right stick (**R3**) on DualSense to capture without pausing. Remap them in **Keyboard** and **Gamepad**. Existing bindings take priority.

**Restart game** asks before rebooting. Save through the game first.

Choose **Create desktop shortcut** and confirm to make a Windows shortcut for the current game and profile. The shortcut opens the Player directly with its own generated game icon. Existing shortcuts are preserved. Moving the Player, ROM or Data folder can break links. Remove the stale shortcut and create it again. Keep shortcuts private because they contain local paths.

## Adjust settings

The pause menu and startup popup use SDL’s original pixel lettering. Windows GDI+ draws the lettering and controller icons at the panel’s current resolution. Resizing the window or switching to borderless fullscreen resizes the panel. Gameplay and saved screenshots keep their original pixel dimensions.

For four seconds at launch, a hint in the lower-right corner shows settings, exit and fast-forward shortcuts. It starts with controller prompts if a gamepad is connected, follows keyboard or gamepad button input and disappears on gameplay input. Disable **Show startup hints** on Playback to hide it on future launches.

In the v1.3.0 preview the pause screen starts with **Resume** and **Saves and profiles**. Display switches immediately. Adjust volume with Left or Right, or select it to mute. Open **Controls** to remap buttons or **More settings** for the full tabs. Esc or Circle returns from a tab to the pause screen. Select Resume to apply changes. The 3DS preview plays a short volume sample too.

Open Settings during gameplay to pause the game. Prompts follow the last input. Closing the window discards unapplied settings.

| Action | Keyboard | DualSense |
| --- | --- | --- |
| Open Settings | F1 | Click and release the touchpad |
| Previous / next tab | Shift+Tab / Tab | L1 / R1 |
| Move or adjust | Arrow keys | D-pad or left stick |
| Select | Enter | Cross |
| Back or resume | Esc | Circle |

Save in-game before exiting. Closing the Player only writes existing save RAM.

- On the **keyboard**, press **Esc** during gameplay to open the exit prompt. In the preview, select Exit with Right and confirm with Enter, or press Esc to cancel.
- On **DualSense**, in the v1.3.0 preview, hold the touchpad for two seconds until the bar fills. Cancel is selected first. Move right to Exit and press Cross to confirm, or Circle to go back. A shorter press opens Settings.

You can also choose **Exit game** in Settings. Remap the exit shortcuts under **Keyboard** or **Gamepad**. Reset the corresponding page to restore its default. Older L2 exit bindings move to the touchpad once.

- **Playback** starts at 50% volume. Adjust in 5% steps or mute. Choose a resizable window or borderless fullscreen at desktop resolution. Earlier borderless and fullscreen preferences both open in borderless fullscreen. Integer scaling uses whole pixels. Background play and sound continue by default. Minimizing pauses playback. You can change these behaviors independently.
- **Keyboard** and **Gamepad** each map one input per action. Select an action, then press its new key or button. Reusing a binding swaps the two actions. Esc or a settings shortcut cancels capture. Menu controls stay fixed. Adjust left-stick movement and deadzone on Playback.
- **Disconnect** pauses by default. Reconnect and press Circle on DualSense or resume with Esc on the keyboard. Background input is ignored. Release held controls when returning to the game.

Use the keyboard arrow keys or the controller D-pad to move left or right on the volume slider to hear the last half-second of game audio at the new level while gameplay stays paused. Silent scenes use a brief tone. Mute and 0% silence the preview.

Settings apply on resume. GB, GBC and GBA share `Config/player.json`. Nintendo DS uses `Config/player-nds.json`. If the Player reports invalid settings, move the affected file aside and restart. Preserve Config and Data when upgrading.

## Profiles, states and recovery

From v1.2.3, total playtime across profiles appears at the top right of each cover in grid view and just left of the favourite star in list view. Under a minute shows as `0m` and 62 minutes as `1h 2m`. Open **Saves** to see the current session and profile totals. **Switch profile** shows the other totals. The timer counts real time during play, including fast-forward, and stops during pauses. Totals start with this update and display whole minutes. Earlier playtime cannot be reconstructed.

### Collections

Click the folder button **Collections**, press **C** on the keyboard or use the controller shoulder buttons. Select a collection to open it directly. **New collection** opens an empty folder after you enter a name on the keyboard and save it.

The search bar between **Collections** and the sort button filters All games, Favourites or the current folder. Click it or press **/** to type. Enter returns to the results. Click **×** to clear the search.

Inside a collection, **Add or remove games** lists the whole library. Its own search field matches titles and platforms independently of the library search. Select a game to toggle its membership immediately. Choose **Done** to return. A game can belong to multiple collections. **Rename** and **Delete collection** apply to this folder only. Deleting a collection leaves games, favourites and saves intact.

Press Up from the first row to reach the folder controls, then Left or Right to choose an action. Down returns to the games. Esc or the controller cancel button returns to the collection picker.

Keep `Config/collections.json` when moving your library. Managed games keep their membership through title changes. Loose ROMs use their filename, so changing the filename breaks the association.

### Play history

Open a game card and choose **Play history**. Use the mouse wheel, arrow keys or D-pad to browse the ten most recent sessions across active profiles. The date and time show the last activity in local time. Choose **Back** to return to the game menu.

Session counts and longest sessions start with v1.2.7. Total time includes earlier recorded playtime. Pausing or restarting the game within the Player keeps the same session. Closing the Player or switching profiles ends it. Deleting a profile hides its history until you restore it. Duplicating a profile starts a fresh history.

Highlight Quick or a numbered slot in **Save state** or **Load state** to preview its saved frame. New previews store the full native frame and scale to fit the menu. DS previews include both screens. Existing smaller previews keep their original detail until you save that slot again. Older states or slots without a matching image show **No preview** and can still be loaded if compatible.

Save through the game before switching profiles or restoring progress. Open **Saves**, the first Settings tab. The top line identifies the active profile.

- On the **keyboard**, press F1 to open Settings. Navigate with the arrow keys, confirm with Enter and cancel with Esc.
- On **DualSense**, click the touchpad to open Settings. Navigate with the D-pad or left stick, confirm with Cross and cancel with Circle.

- **Switch profile** opens a list of nine profiles. Select a different profile, review the current and destination names, then confirm to restart. Cancel returns to the list without switching. The Player remembers the last profile. An explicit launch such as `ROMGarden.Player.exe "game.gba" --profile 2` lets you open another profile alongside the first. One profile can only have one writer.
- **Duplicate** starts another playthrough from the current in-game save. Save through the game first. Under **Switch profile**, highlight an empty slot, press D on the keyboard or Triangle on DualSense, then confirm. The copy starts at zero playtime without states, backups or cheats. Select the copy to switch to it.
- **Delete** moves an inactive profile and all its progress into storage for recovery. Highlight the profile, press Delete on the keyboard or Triangle on DualSense, then confirm. Switch away first and close any other Player using that profile.
- **Restore** brings back the entire profile. Select a red **Deleted** slot and confirm. Switching to a restored profile boots the game normally. Continue uses the last save made through the game. To return to a snapshot, choose **Saves > Load state** on the restored profile and select the matching thumbnail. The slot stays reserved while deleted. Restore before using its desktop shortcut or updating the ROM. Recovery belongs to the original game revision.
- **Permanently delete** frees a slot. On a red **Deleted** slot, press Delete on the keyboard or Triangle on DualSense again. Review the profile name and number before confirming **Delete forever**. This erases that profile's in-game saves, states, backups, cheats and playtime. Esc or Circle cancels. A shortcut for that slot will open whichever profile occupies it next.
- **Rename** keeps the same profile ID. On the keyboard, press F2, type up to 22 printable ASCII characters and press Enter. On DualSense, press Square to start editing. Use Cross to add a character, Triangle to delete, R1 to change case and Options to save.
- **Save state** and **Load state** each open a slot list with Quick and 1–9. Select a slot, then confirm to save, overwrite or load. Cancel returns to the slot list. After saving, a green banner names the slot in the Saves menu. After loading, the slot appears over gameplay for two seconds. Load checks game, profile, core name/version and checksum. The game boots normally on the next launch. Native in-game saves remain separate.
- **Back up in-game save** creates a timestamped, verified copy of the playing profile's native save. Open **Restore backup**, select a timestamp and confirm to restart. The Player protects existing native progress before a restore or state load. To permanently delete one backup, highlight its timestamp, press Delete on the keyboard or the left face button (Square on PlayStation, X on Xbox, Y on Nintendo), then confirm. Esc or the controller cancel button returns to the list. Deleting a backup leaves the active save and states alone.
- **Export in-game save** copies the active profile's raw save to a new .sav file. Save through the game's own menu first. Choose an unused filename in the Windows file picker.
- **Import in-game save** accepts a raw .sav or .srm file. Choose the correct game and profile first. Matching file size alone cannot identify a game. Emulator snapshots and saves with extra headers are unsupported. After the Windows picker closes, check the profile and filename in the Player. Click **Import and restart** or confirm with Enter or your controller. Cancel to keep playing. Import discards unsaved progress. The Player checks the size and verifies a backup of any current save before replacing it. Use **Restore backup** to undo the import.

Existing saves retain their path under `Data/<ROM SHA-256>/Profiles/default/Saves/game.sav`. Profile 1 uses this folder and makes a verified backup on first adoption. Other profiles use numbered folders. Keep Data and Config when upgrading. The Player checks save RAM every five seconds, on pause and on normal exit. Forced termination can lose recent changes.

If the Player cannot read a native save and a compatible backup exists, it offers startup recovery. Cancel leaves the original untouched. Restore requires preserving the current file first. Files with invalid sizes are kept as .damaged copies. Damage within an otherwise valid raw save may require manual selection of an older backup from the Saves tab.

Byte-identical loose files share profiles. Managed imports have independent profiles. The Player accepts files up to 32 MiB for GB, GBC and GBA, or 512 MiB for DS. Profile import/export and independent RTC files are deferred. Test new builds with a spare profile.

## Cheat codes

**Manual testing pending.** Automated tests cover code entry, activation and profile separation. A real-game playtest is still needed to verify the effect of a compatible code.

Open **Saves → Cheat codes** on a spare profile. Back up first. Codes can damage progress and turning them off cannot reverse changes already written to memory or a save.

Each profile has ten groups. Existing codes appear in group 1. Use the left and right arrow keys or controller D-pad to change groups. Press F2 or the left face button to rename one using the profile name editor.

1. Choose **Edit codes**. Separate lines with `+` or paste multiple lines together.
   - **Keyboard** — Type hexadecimal codes or paste with Ctrl+V. Backspace erases one character, Delete clears the field and Esc discards edits.
   - **DualSense** — Triangle pastes, Square clears the field and Circle discards edits.
2. Press Enter on the keyboard or Cross on DualSense to save. An empty field clears the selected group codes. Each line takes 6, 8 or 9 hex digits for GB/GBC, 12 or 16 for GBA, and 16 for DS. Enable up to 64 lines across all groups.
3. Select **Enable for this session** to send the group to the emulator. The core cannot confirm a code works. Return here to disable the group. Saving edits disables only that group. Restarting or switching profiles turns off every group. The Player never downloads codes.
