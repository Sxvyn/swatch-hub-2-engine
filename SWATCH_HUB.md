# Swatch Hub 2

Swatch Hub 2 is a console-style game system for Windows: one program (`SwatchHub2.exe`) with its own
Home screen that runs your games itself. It is built on [Lichii](https://github.com/zortos293/Lichii)
(itself derived from Eden, yuzu and Sudachi) and, like them, is GPL-3.0-or-later.

## What Swatch Hub 2 adds
- **Home screen** (`src/lichii/swatch/swatch_home.*`): the start screen. A row of game tiles with the
  selected one glowing, a dock (All Software, Add Games, Album, Controllers, Settings, Full Screen,
  Power), clock, Wi-Fi and battery, button hints, and the selected game's art as the backdrop.
  Recently played games come first. Lichii's full library is still there behind **All Software**.
- **Home overlay**: press the controller's **Home** button on its own (or **Ctrl+H**) during a game.
  The game pauses and Home appears over it, see-through. Resume, close the game, or pick another
  game. Press Home again to go straight back.
- **Controller navigation** (`src/lichii/swatch/swatch_glue.*`): D-pad or left stick to move,
  **A** to start, **B** to go back, **X** or **+** for options. Home + other buttons keeps working
  for Lichii's own shortcuts.
- **Branding**: `SwatchHub2.exe`, window title and icon.
- **Builds**: `.github/workflows/release-binaries.yml` builds the Windows binary (profile-guided)
  on pushes to `swatch-hub-2`, with Lichii's update checker off so it never replaces this program.
- **Hub bridge** (`src/lichii/hub/`): optional pipe for an external launcher, kept for compatibility.

## Your files
Settings, keys, firmware and game folders are read from the same place Lichii uses
(`%APPDATA%\lichii`), so an existing Lichii setup works as is. Games and keys come from you.

## Keeping up with Lichii
```
git remote add upstream https://github.com/zortos293/Lichii
git fetch upstream nx2
git merge upstream/nx2
```
