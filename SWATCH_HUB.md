# Swatch Hub 2 engine

This is a fork of [Lichii / Eglantine](https://github.com/zortos293/Eglantine) used as the game engine for
[Swatch Hub 2](https://github.com/Sxvyn/Swatch-Hub-2), a console-style home menu for Windows.
It is GPL-3.0-or-later like the project it comes from.

## What this fork adds
- **Hub bridge** (`src/lichii/hub/`): when started with `SWATCHHUB_BRIDGE=1`, Lichii opens the local
  pipe `\\.\pipe\swatchhub2-engine`. Swatch Hub 2 sends one command per line:
  `status`, `pause`, `resume`, `stop`, `focus`. Lichii answers `ok <command>`,
  `status <idle|running|paused> <title>` or `error <text>`, and pushes `event started <title>` and
  `event stopped`. In this mode Lichii closes when the game stops, so you land back on the hub's Home.
- **Library export**: after every library scan Lichii writes `%APPDATA%\lichii\hub\library.json`
  with each game's real title, path and program id, and its icon as `hub\icons\<id>.png`.
- **Builds**: `.github/workflows/release-binaries.yml` builds the Windows PGO binary on pushes to
  `swatch-hub-2`, with Lichii's own update checker turned off so it never replaces this engine.

## Keeping up with Lichii
```
git remote add upstream https://github.com/zortos293/Eglantine
git fetch upstream nx2
git merge upstream/nx2
```
