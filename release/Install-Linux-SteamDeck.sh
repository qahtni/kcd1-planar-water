#!/usr/bin/env bash
# Planar Water Reflections @VERSION@ - installer for Steam Deck / Linux (Proton).
#   bash Install-Linux-SteamDeck.sh [game folder]
# Run it from the extracted archive, wherever that is (Downloads, Mods/PlanarWaterReflections, ...).
# It finds the game itself: in the folder around it (Mods/<mod>), else in every Steam library
# (native and Flatpak Steam, SD cards and other drives Steam knows about), else in Heroic (GOG, Epic)
# and ~/Games. A game folder given as the first argument wins over all of that.
# What it does (nothing else):
#   1. Checks the game is closed.
#   2. Copies the mod to Mods/PlanarWaterReflections (unless it is already there, e.g. from Vortex).
#   3. Adds the mod to Mods/mod_order.txt if that file exists and does not list it yet.
#   4. Copies install/PlanarWaterReflections.asi (the plugin) and install/version.dll (Ultimate ASI Loader)
#      next to KingdomCome.exe, and PlanarWaterReflections.ini if there is none yet. A different version.dll that is already there is left alone.
#   5. Copies the game's own Bin/Win64Shared/d3dcompiler_47.dll (Microsoft's shader compiler) next to
#      KingdomCome.exe: Proton uses its own compiler otherwise, and that one can't build the water shader.
#   6. Steam: adds the line "version"="native,builtin" to the game's Proton prefix (DLL overrides in
#      user.reg, backup kept), so Proton loads version.dll from the game folder, and puts
#      WINEDLLOVERRIDES="version=n,b" in front of the game's launch options (the same setting, kept
#      even if the prefix is reset). Steam has to be closed for the launch option: it rewrites its
#      settings file when it exits. If Steam is running, the installer asks you to close it, or tells
#      you what to type in yourself. Backup kept.
#   7. Copies the uninstaller to the game folder as PlanarWaterReflections-Uninstall.sh.
set -u

# Started by double-click (no terminal): reopen in a terminal so the messages stay readable.
if [ ! -t 1 ] && [ -z "${PWR_TERM:-}" ] && { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; }; then
  command -v konsole >/dev/null && PWR_TERM=1 exec konsole --hold -e bash "$0" "$@"
  command -v xterm >/dev/null && PWR_TERM=1 exec xterm -hold -e bash "$0" "$@"
fi

ASI_SHA=@ASI_SHA@   # install/PlanarWaterReflections.asi
die() { echo; echo "ERROR: $*"; echo "Nothing more was changed."; exit 1; }
@COMMON_SH@

SELF=$(cd "$(dirname "$0")" && pwd -P)
echo "Planar Water Reflections @VERSION@ - install"
pick_game "$@"
[ "$SELF" != "$GAME" ] || die "Extract the archive into a folder of its own (for example Downloads), not into the game folder itself."
pgrep -f '[K]ingdomCome\.exe' >/dev/null && die "The game is running. Close it first."
for f in Data/PlanarWaterReflections.pak install/PlanarWaterReflections.asi install/PlanarWaterReflections.ini install/version.dll; do [ -f "$SELF/$f" ] || die "$f is missing from $SELF."; done
[ "$(sha "$SELF/install/PlanarWaterReflections.asi")" = "$ASI_SHA" ] || die "install/PlanarWaterReflections.asi is damaged. Download the mod again."
[ "$(sha "$SELF/install/version.dll")" = "$UAL_SHA" ] || die "install/version.dll is damaged. Download the mod again."

# 1. Mod files
INMODS=; COPIES=; NCOPIES=0
[ -d "$MODS" ] && [ "$(cd "$SELF/.." && pwd -P)" = "$(cd "$MODS" && pwd -P)" ] && INMODS=1
for p in "$MODS"/*/Data/PlanarWaterReflections.pak; do
  [ -f "$p" ] || continue; p=$(dirname "$(dirname "$p")")
  [ -n "$INMODS" ] && [ "$(cd "$p" && pwd -P)" = "$(cd "$SELF" && pwd -P)" ] || { COPIES="$COPIES${COPIES:+, }Mods/$(basename "$p")"; NCOPIES=$((NCOPIES + 1)); }
done
case "$INMODS:$NCOPIES" in
  1:0) ;;
  1:*) die "There is another copy of this mod: $COPIES. Delete it (or remove it in Vortex), then run this again.";;
  :0|:1) ;;
  :*) die "There is more than one copy of this mod: $COPIES. Delete all but one, then run this again.";;
esac
if [ -d "$MODS" ] && [ "$(cd "$SELF/.." && pwd -P)" = "$(cd "$MODS" && pwd -P)" ]; then
  MODDIR=$SELF; echo "Mod files: already in Mods/$(basename "$MODDIR")."
else
  MODDIR=
  for p in "$MODS"/*/Data/PlanarWaterReflections.pak; do [ -f "$p" ] && { MODDIR=$(dirname "$(dirname "$p")"); break; }; done
  if [ -n "$MODDIR" ] && grep -qsi 'PlanarWaterReflections\.pak' "$MODS"/vortex.deployment*.json; then
    echo "Mod files: Mods/$(basename "$MODDIR") (installed by Vortex)."
  else
    [ -n "$MODDIR" ] || MODDIR=$MODS/PlanarWaterReflections
    # a merged mod folder has a manifest and a readme of its own: they stay
    ours() { [ ! -e "$MODDIR/$1" ] || grep -qsi 'Planar Water Reflections' "$MODDIR/$1"; }
    mkdir -p "$MODDIR/Data" && { ! ours mod.manifest || cp --remove-destination "$SELF/mod.manifest" "$MODDIR/mod.manifest"; } && { ! ours README.txt || cp --remove-destination "$SELF/README.txt" "$MODDIR/README.txt"; } &&
      cp --remove-destination "$SELF/Data/PlanarWaterReflections.pak" "$MODDIR/Data/PlanarWaterReflections.pak" || die "Could not copy the mod to $MODDIR."
    echo "Mod files: copied to Mods/$(basename "$MODDIR")."
  fi
fi
NAME=$(basename "$MODDIR")

# 2. mod_order.txt (when it exists, the game loads only the mods listed in it)
MO=$(find -L "$MODS" -maxdepth 1 -iname mod_order.txt 2>/dev/null | head -n 1)
if [ -z "$MO" ]; then
  echo "mod_order.txt: not present, nothing to add."
elif tr -d '\r' < "$MO" | grep -qixF -- "$NAME"; then
  echo "mod_order.txt: already lists $NAME."
else
  if [ -s "$MO" ] && [ "$(tail -c 1 "$MO" | od -An -tx1 | tr -d ' ')" != "0a" ]; then printf '\r\n' >> "$MO"; fi
  printf '%s\r\n' "$NAME" >> "$MO" || die "Could not add $NAME to Mods/mod_order.txt."
  echo "mod_order.txt: added $NAME."
fi

# 3. The plugin and its loader (--remove-destination: a file that is a link into another folder must not change the file there)
cp --remove-destination "$SELF/install/PlanarWaterReflections.asi" "$B/PlanarWaterReflections.asi" || die "Could not copy the plugin to $B."
rm -f "$B/PlanarWaterReflections.log"
[ -e "$B/PlanarWaterReflections.ini" ] || cp "$SELF/install/PlanarWaterReflections.ini" "$B/" || die "Could not copy the settings file to $B."
echo "Plugin: $BN/PlanarWaterReflections.asi copied."
if [ -e "$B/version.dll" ] && [ "$(sha "$B/version.dll")" != "$UAL_SHA" ]; then
  echo "Loader: $BN/version.dll is already there and is a different file. Left alone."
  echo "        If it is an ASI loader, the mod loads through it. Check $BN/PlanarWaterReflections.log after a start."
else
  cp --remove-destination "$SELF/install/version.dll" "$B/version.dll" || die "Could not copy version.dll to $B."
  cp --remove-destination "$SELF/install/Ultimate-ASI-Loader-LICENSE.txt" "$B/Ultimate-ASI-Loader-LICENSE.txt" 2>/dev/null
  echo "Loader: $BN/version.dll copied (Ultimate ASI Loader)."
fi

# 4. Microsoft's shader compiler from the game's own files
HLSL=$(compiler_of_game)
if [ -z "$HLSL" ]; then
  if [ -e "$B/d3dcompiler_47.dll" ]; then echo "Shader compiler: $BN/d3dcompiler_47.dll is already there."
  else echo "Shader compiler: the game's own d3dcompiler_47.dll was not found. IMPORTANT: without it the water looks wrong on Proton."
    echo "        Get it with: protontricks 379430 d3dcompiler_47"; fi
elif [ ! -e "$B/d3dcompiler_47.dll" ]; then
  cp "$HLSL" "$B/d3dcompiler_47.dll" || die "Could not copy d3dcompiler_47.dll to $B."
  echo "Planar Water Reflections put d3dcompiler_47.dll here; its uninstaller removes both files." > "$B/d3dcompiler_47.dll.PlanarWater"
  echo "Shader compiler: the game's own d3dcompiler_47.dll copied to $BN."
elif cmp -s "$HLSL" "$B/d3dcompiler_47.dll"; then echo "Shader compiler: already in $BN."
else echo "Shader compiler: $BN/d3dcompiler_47.dll is already there and is a different file. Left alone."
fi

# 5. Proton: let it load version.dll from the game folder (Wine prefers its own copy otherwise)
PFX=0; LO=0
if is_steam_game; then
  prefix_add

  mapfile -t cfgs < <(user_configs)
  if [ ${#cfgs[@]} -eq 0 ]; then
    echo "Steam launch option: no Steam user settings found."
  elif ! command -v python3 >/dev/null; then
    echo "Steam launch option: python3 is missing, so it can't be added automatically."
  elif lo_py check "${cfgs[@]}"; then
    echo "Steam launch option: already set."; LO=1
  elif wait_steam_closed; then
    echo "Steam launch option:"
    lo_py add "${cfgs[@]}" && LO=1
  fi
fi
if [ $LO = 0 ]; then
  SUG=; CONFLICT=0
  if is_steam_game && [ ${#cfgs[@]} -gt 0 ] && command -v python3 >/dev/null; then
    SUG=$(lo_py suggest "${cfgs[@]}" 2>/dev/null)
    lo_py conflict "${cfgs[@]}" && CONFLICT=1
  fi
  echo
  if ! is_steam_game; then
    echo "IMPORTANT: one step left, the mod does not load without it."
    echo "  Heroic/Lutris: in the game's settings add the environment variable WINEDLLOVERRIDES with the value version=n,b"
  else
    if [ $CONFLICT = 1 ]; then
      echo "IMPORTANT: the mod will not load yet. The game's launch options give version.dll another setting, and that one"
      echo "wins. Change the launch options yourself:"
    elif [ $PFX = 1 ]; then
      echo "Steam launch option: not added. The mod still loads through the Proton prefix setting."
      echo "To add the launch option as well (it survives a reset of the prefix), close Steam and run this"
      echo "again, or add it yourself:"
    else
      echo "IMPORTANT: the mod will not load yet. Close Steam and run this again, or add the launch option yourself:"
    fi
    if [ -n "$SUG" ]; then
      echo "  Steam: right-click Kingdom Come: Deliverance > Properties > General > Launch Options, and set it to:"
      echo "    $SUG"
    else
      echo "  Steam: right-click Kingdom Come: Deliverance > Properties > General > Launch Options."
      echo "  If the field is empty, enter: WINEDLLOVERRIDES=\"version=n,b\" %command%"
      echo "  If something is there already, keep it:"
      echo "  - without a WINEDLLOVERRIDES in it, put this directly in front of %command%: env WINEDLLOVERRIDES=version=n,b"
      echo "    (no %command% in it: put the line above in front of it);"
      echo "  - with one, put its whole value in single quotes and start it with version=n,b, for example"
      echo "    WINEDLLOVERRIDES='version=n,b;dxgi=n,b'"
    fi
  fi
fi

cp --remove-destination "$SELF/Uninstall-Linux-SteamDeck.sh" "$GAME/PlanarWaterReflections-Uninstall.sh" &&
  echo "Uninstaller copied to the game folder: PlanarWaterReflections-Uninstall.sh"
echo
echo "Done. Start the game; the first start builds the new water shader once."
echo "To check: $BN/PlanarWaterReflections.log then says \"hooks installed\". No such file = the loader did not start (README.txt)."
