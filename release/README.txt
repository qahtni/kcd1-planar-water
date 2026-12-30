PLANAR WATER REFLECTIONS @VERSION@
Kingdom Come: Deliverance (1.9.8)
Author: mrtaxerman

The game's rivers and ponds only reflect what is on the screen at that moment.
This mod draws the surroundings a second time, mirrored at the water, so the
far bank, trees and houses stay in the reflection when you look down.

FILES IN THIS ARCHIVE
- mod.manifest, Data\PlanarWaterReflections.pak: the mod (an edited copy of the
  game's water shader under a new name).
- install\PlanarWaterReflections.asi: the plugin. It draws the mirrored picture
  and gives the water the new shader, in memory only.
- install\PlanarWaterReflections.ini: the settings.
- install\version.dll: Ultimate ASI Loader 10.0.2 by ThirteenAG (MIT license,
  included). It loads the plugin.
- install\THIRD_PARTY.txt: license of AMD's FidelityFX code in the shader.
- Install-Windows.bat, Uninstall-Windows.bat
- Install-Linux-SteamDeck.sh, Uninstall-Linux-SteamDeck.sh
  Plain text: open them in a text editor to see exactly what they do.

INSTALL (WINDOWS)
1. Extract the archive anywhere, for example to Downloads.
2. Double-click Install-Windows.bat in the extracted folder.
If it doesn't find the game, it asks for the game folder: the one that holds
Bin, Data and Engine. Paste its path, or drag the folder onto
Install-Windows.bat.

INSTALL WITH VORTEX
1. Install and enable the mod in Vortex.
2. In Vortex, right-click the mod > Open in File Manager, and double-click
   Install-Windows.bat. It leaves the mod files to Vortex and only installs
   the plugin.

INSTALL ON STEAM DECK / LINUX
1. Switch to Desktop Mode, exit Steam, extract the archive.
2. Open a terminal in the extracted folder and run
     bash Install-Linux-SteamDeck.sh
For a game in an unusual place add its folder:
  bash Install-Linux-SteamDeck.sh "/path/to/KingdomComeDeliverance"
In Heroic or Lutris, add the environment variable WINEDLLOVERRIDES with the
value version=n,b to the game yourself.
The installer also copies the game's own Bin\Win64Shared\d3dcompiler_47.dll
next to KingdomCome.exe. Proton's own shader compiler can't build the water
shader: without that file the water is flat and brown.

INSTALL BY HAND
1. In the game folder, create Mods\PlanarWaterReflections and copy
   mod.manifest and the Data folder into it.
2. Copy PlanarWaterReflections.asi, PlanarWaterReflections.ini and version.dll
   from install next to KingdomCome.exe: Bin\Win64, on Epic
   Bin\Win64MasterMasterEpicPGO.
3. If Mods\mod_order.txt exists, add PlanarWaterReflections on a new line.
4. Linux: copy Bin\Win64Shared\d3dcompiler_47.dll next to KingdomCome.exe and
   set the launch option WINEDLLOVERRIDES="version=n,b" %command%

MAC (CROSSOVER)
There is no installer for the Mac. Install by hand (steps 1 to 3 above), then:
1. Copy Bin\Win64Shared\d3dcompiler_47.dll next to KingdomCome.exe. Without
   it the water is flat and brown.
2. In CrossOver open the bottle > Wine Configuration > Libraries and add
   "version" (native, then builtin). The Mac installer of my DLSS mod has
   already done this.
Tried on one MacBook Air M5 with CrossOver 26.3 (D3DMetal), next to my DLSS
mod.

SETTINGS
PlanarWaterReflections.ini next to KingdomCome.exe, explained in the file. If
the mod costs too much, lower ViewDistance first (0.2, or 0.1), then
UpdatesPerSecond (15). It costs processor time only while water is in view.

DOES IT WORK?
Open PlanarWaterReflections.log next to KingdomCome.exe:
- "hooks installed": the mod is active.
- "PlanarWaterReflections.pak is in no folder under Mods": the plugin is there,
  the mod folder is not. Run the installer again.
- No such file: the loader did not start. Windows: run the installer again.
  Linux: check the launch option above.
Please post the log with a problem report.

GOOD TO KNOW
- Tested in game with the Steam version 1.9.8@TESTED@.
  The installer also finds GOG, Epic and Xbox app copies, which I can't test.
- Known issue with my DLSS mod (2.0.5 and older): the game can crash when you
  switch the DLSS mode near water. Until the next DLSS mod version fixes it,
  change the mode away from water.
- The first time you are near water after installing, the game can freeze for
  a few seconds in total: it builds some shaders once and keeps them afterwards.
- Does not work together with other mods that replace WaterVolume.cfx.
- No game file is replaced.

UNINSTALL
In the game folder, double-click PlanarWaterReflections-Uninstall.bat (Windows)
or run
  bash PlanarWaterReflections-Uninstall.sh
(Steam Deck / Linux). With Vortex, remove the mod in Vortex afterwards. The
loader stays if another .asi plugin still uses it.
By hand: delete PlanarWaterReflections.asi, .ini and .log,
Mods\PlanarWaterReflections and its line in mod_order.txt. Delete version.dll
and dinput8.dll only if no other .asi mod is left. Linux: also delete
Bin\Win64\d3dcompiler_47.dll if the installer put it there.
