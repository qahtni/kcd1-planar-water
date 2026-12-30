# Planar Water Reflections

A mod for **Kingdom Come: Deliverance** (1.9.8), by mrtaxerman.

The game's rivers and ponds only reflect what is on the screen at that moment. This mod draws the surroundings a second time, mirrored at the water, so the far bank, trees and houses stay in the reflection when you look down.

Changes: [CHANGELOG.md](CHANGELOG.md).

## Requirements

- Game version 1.9.8. The installer also finds GOG, Epic and Xbox app copies, which I can't test.
- Known issue with my DLSS mod (2.0.5 and older): the game can crash when you switch the DLSS mode near water. Until the next DLSS mod version fixes it, change the mode away from water.
- The first time you are near water after installing, the game can freeze for a few seconds in total: it builds some shaders once and keeps them afterwards.
- Not compatible with other mods that replace `WaterVolume.cfx`.

## Install

- **Windows:** extract the archive anywhere and double-click `Install-Windows.bat`.
- **Vortex:** install and enable the mod, then right-click it > Open in File Manager and double-click `Install-Windows.bat`.
- **Steam Deck / Linux:** Desktop Mode, exit Steam, run `bash Install-Linux-SteamDeck.sh` in the extracted folder. It also copies the game's own `d3dcompiler_47.dll` next to `KingdomCome.exe`, because Proton's shader compiler can't build the water shader.
- **Mac (CrossOver):** no installer. Install by hand and copy `Bin/Win64Shared/d3dcompiler_47.dll` next to `KingdomCome.exe`; see `README.txt`. Tried on one MacBook Air M5 with CrossOver 26.3.

By hand: see `README.txt` in the archive. Uninstall: `PlanarWaterReflections-Uninstall` in the game folder.

## Settings

`PlanarWaterReflections.ini` next to `KingdomCome.exe`. The reflection is a second, smaller drawing of the scene, so it costs processor time, but only while water is in view (`SkipHidden=1`). If that is too much, lower `ViewDistance` first, then `UpdatesPerSecond`.

## Building from source

Needs mingw-w64, python3, 7z and your own copy of the game (the stock water shader is read from it; no game files are stored here).

```sh
asi/build.sh static                                             # -> asi/out/PlanarWaterReflections.asi
release/build_release.sh GAME_FOLDER dinput8.dll UAL-LICENSE    # -> build/release/PlanarWaterReflections-<version>.7z
bash release/test_linux_install.sh build/release/PlanarWaterReflections
```

`dinput8.dll` is the one of Ultimate ASI Loader v10.0.2 (x64, NoPDB).

## Credits and licence

Screen reflections: ray march from AMD FidelityFX SSSR (MIT, [THIRD_PARTY.md](THIRD_PARTY.md)). [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG (MIT). The rest of the code is public domain under [The Unlicense](LICENSE).
