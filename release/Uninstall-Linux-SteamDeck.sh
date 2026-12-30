#!/usr/bin/env bash
# Planar Water Reflections @VERSION@ - uninstaller for Steam Deck / Linux (Proton).
#   bash PlanarWaterReflections-Uninstall.sh [game folder]
# Works from the game folder (the installer leaves a copy there as PlanarWaterReflections-Uninstall.sh),
# from Mods/PlanarWaterReflections, or from the extracted archive anywhere else (it then finds the game
# the same way the installer does).
# What it does:
#   1. Deletes PlanarWaterReflections.asi, its settings and log, and the copy of d3dcompiler_47.dll next to KingdomCome.exe.
#   2. If no other .asi plugin is left there: deletes version.dll (only the one this mod installs) and
#      takes the Proton prefix line and the Steam launch option out again.
#   3. Deletes the mod folder and its line in Mods/mod_order.txt
#      (skipped for a Vortex-installed copy: remove that one in Vortex).
#   4. Deletes PlanarWaterReflections-Uninstall.sh from the game folder.
set -u

if [ ! -t 1 ] && [ -z "${PWR_TERM:-}" ] && { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; }; then
  command -v konsole >/dev/null && PWR_TERM=1 exec konsole --hold -e bash "$0" "$@"
  command -v xterm >/dev/null && PWR_TERM=1 exec xterm -hold -e bash "$0" "$@"
fi

die() { echo; echo "ERROR: $*"; exit 1; }
@COMMON_SH@

SELF=$(cd "$(dirname "$0")" && pwd -P)
# the copy in the game folder works on that game only, never on another copy
[ $# = 0 ] && [ "$(basename "$0")" = PlanarWaterReflections-Uninstall.sh ] && set -- "$SELF"
echo "Planar Water Reflections @VERSION@ - uninstall"
pick_game "$@"
pgrep -f '[K]ingdomCome\.exe' >/dev/null && die "The game is running. Close it first."

# 1. The plugin and its loader
rm -f "$B/PlanarWaterReflections.asi" "$B/PlanarWaterReflections.log" "$B/PlanarWaterReflections.ini"
[ ! -e "$B/PlanarWaterReflections.asi" ] || die "Could not delete $BN/PlanarWaterReflections.asi. Is the game folder write-protected?"
echo "Plugin: $BN/PlanarWaterReflections.asi removed."
HLSL=$(compiler_of_game)
if [ -e "$B/d3dcompiler_47.dll.PlanarWater" ] && [ -n "$HLSL" ] && [ -e "$B/d3dcompiler_47.dll" ] && cmp -s "$HLSL" "$B/d3dcompiler_47.dll"; then
  rm -f "$B/d3dcompiler_47.dll"; [ ! -e "$B/d3dcompiler_47.dll" ] || die "Could not delete $BN/d3dcompiler_47.dll. Is the game folder write-protected?"
  echo "Shader compiler: the copy in $BN removed."
fi
rm -f "$B/d3dcompiler_47.dll.PlanarWater"
LOADER_GONE=0
if [ ! -e "$B/version.dll" ]; then
  echo "Loader: no version.dll there."; LOADER_GONE=1
elif [ "$(sha "$B/version.dll")" != "$UAL_SHA" ]; then
  echo "Loader: $BN/version.dll is not the file this mod installs. Left alone."
elif other_asi; then
  echo "Loader: another .asi plugin is still in $BN. version.dll left in place for it."
else
  rm -f "$B/version.dll" "$B/Ultimate-ASI-Loader-LICENSE.txt"
  [ ! -e "$B/version.dll" ] || die "Could not delete $BN/version.dll. Is the game folder write-protected?"
  echo "Loader: $BN/version.dll removed."; LOADER_GONE=1
fi

# 2. The mod folder
MO=$(find -L "$MODS" -maxdepth 1 -iname mod_order.txt 2>/dev/null | head -n 1)
for pak in "$MODS"/*/Data/PlanarWaterReflections.pak; do
  [ -f "$pak" ] || continue
  D=$(dirname "$(dirname "$pak")"); N=$(basename "$D")
  if grep -qsi 'PlanarWaterReflections\.pak' "$MODS"/vortex.deployment*.json; then
    echo "Mods/$N was installed by Vortex: remove the mod in Vortex now."
    continue
  fi
  # only this mod's own files: a merged mod folder may hold other things
  for f in mod.manifest README.txt; do grep -qsi 'Planar Water Reflections' "$D/$f" && rm -f -- "$D/$f"; done
  rm -f -- "$D/Data/PlanarWaterReflections.pak" "$D/"{Install,Uninstall}-{Windows.bat,Linux-SteamDeck.sh} \
    "$D/install/"{PlanarWaterReflections.asi,PlanarWaterReflections.ini,version.dll,THIRD_PARTY.txt,Ultimate-ASI-Loader-LICENSE.txt}
  rmdir -- "$D/Data" "$D/install" "$D" 2>/dev/null
  [ ! -e "$D/Data/PlanarWaterReflections.pak" ] || die "Could not delete Mods/$N. Is the game folder write-protected?"
  if [ -e "$D" ]; then echo "Mods/$N: this mod's files deleted. The folder stays, it holds other files."; continue; fi
  echo "Deleted Mods/$N."
  [ -n "$MO" ] || continue
  if (set -o pipefail; tr -d '\r' < "$MO" | N="$N" awk 'tolower($0) != tolower(ENVIRON["N"]) && $0 != "" { printf "%s\r\n", $0 }' > "$MO.pwr-tmp"); then
    mv -f "$MO.pwr-tmp" "$MO" && echo "mod_order.txt: removed $N."
  else rm -f "$MO.pwr-tmp"; echo "mod_order.txt: could not be changed. Take the line $N out by hand."; fi
done

# 3. Proton prefix line and launch option
if [ $LOADER_GONE = 1 ] && is_steam_game && other_steam_copy; then
  echo "Steam settings: another Steam copy of the game still needs them. Left alone."
elif [ $LOADER_GONE = 1 ] && is_steam_game && [ -n "$(lost_steam_copy)" ]; then
  echo "Steam settings: left alone. Steam also has the game in $(lost_steam_copy | head -n 1), a drive that is not connected now,"
  echo "and a copy there may still need them. Left in place they do nothing without the loader."
elif [ $LOADER_GONE = 1 ] && is_steam_game; then
  prefix_remove
  mapfile -t cfgs < <(user_configs)
  if [ ${#cfgs[@]} -gt 0 ] && command -v python3 >/dev/null && { lo_py check "${cfgs[@]}"; [ $? = 3 ]; }; then
    echo "Steam launch option: not set, nothing to remove."
  elif [ ${#cfgs[@]} -gt 0 ]; then
    if ! command -v python3 >/dev/null || ! wait_steam_closed; then
      echo "Steam launch option: not changed. Remove WINEDLLOVERRIDES=\"version=n,b\" from the game's launch options"
      echo "yourself (Properties > General > Launch Options). Left in place it does nothing without the loader."
    else
      echo "Steam launch option:"
      lo_py remove "${cfgs[@]}"
    fi
  fi
fi

rm -f "$GAME/PlanarWaterReflections-Uninstall.sh"
echo
echo "Done. The game is back to its original water."
