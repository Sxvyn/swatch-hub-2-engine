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
- **Settings and All Software in Home**: the Settings button opens Swatch Hub 2's own settings menu
  (General, Library, Graphics, Audio, Controls, System, Multiplayer, Shortcuts); each opens the full
  settings on that page, filling the app window. All Software is Home's own grid of every game.
- **Branding**: `SwatchHub2.exe`, window title, icon and Swatch teal accents. Every "Lichii" in the
  interface reads "Swatch Hub 2" (`swatch_rebrand.h`), except the credits in About. Lichii's
  "What's new" window and in-game menu are replaced by Swatch Hub 2's.
- **Updates from your own GitHub**: Swatch Hub 2 checks `Sxvyn/swatch-hub-2-engine` releases on
  startup, and **Settings → System Update** (or Power → Check for updates) checks on demand. A newer
  `build-N` release with `SwatchHub2-windows-x86_64-pgo.zip` is downloaded and installed in place
  by `SwatchHub2-updater.exe`, then Swatch Hub 2 restarts. Settings, keys and games are kept.
- **Builds**: `.github/workflows/release-binaries.yml` builds the Windows binary (profile-guided) on
  every push to `swatch-hub-2` and publishes it as a release, which is what the updater picks up.
- **Paused game behind Home**: pressing Home grabs the game's current frame first
  (`GRenderWindow::GrabFrame`), then pauses, so the overlay shows the frozen game dimmed behind it.
- **Users**: the avatars at the top left are the console's users. Pick one to play with their own
  saves, **+** adds a user (name and picture), and Options on an avatar edits it. With more than one
  user, starting a game asks "Select a user." first. Removing a user (and their saves) stays in
  Settings > System.
- **Album**: the Album button shows your screenshots, newest first; open one full screen, delete it
  or show it in its folder.
- **Capture button**: the Capture button on a Pro Controller or Joy-Con (player 1 or handheld) saves
  a screenshot to the Album and shows "Captured".
- **Web**: the Web button opens a built-in browser on Google (needs Qt WebEngine at build time;
  otherwise it opens your normal browser). Downloads go to the folder set in **Settings > Downloads**
  (asked the first time), and show on Home as a tile with a progress bar while they run. Game files
  downloaded there are added to the library.
- **Profile photos**: Settings > Profile (or Options on an avatar) > Change photo picks any image;
  it's cropped square and saved as the user's picture, which games see too.
- **Sounds & Music** (`src/lichii/swatch/swatch_sound.*`): menu sounds and a calm built-in Home track,
  both synthesized on first run (no audio files ship). Settings > Sounds & Music turns them on or off,
  sets the volume, or picks your own music file (mp3, wav, ogg, flac...). Needs Qt Multimedia.
- **Keys & Firmware**: Settings > Keys & Firmware installs prod.keys and firmware (from a folder or
  ZIP), or opens the keys folder.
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
