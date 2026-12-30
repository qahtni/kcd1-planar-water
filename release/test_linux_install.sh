#!/usr/bin/env bash
# Tests for Install-/Uninstall-Linux-SteamDeck.sh against fake game folders (no real game or Steam is
# touched: HOME points into a temp folder, pgrep is a stand-in).
#   bash release/test_linux_install.sh BUILT_FOLDER      (BUILD/release/PlanarWaterReflections, made by build_release.sh)
set -u
PKG=$(cd "$1" && pwd -P); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; PASS=0; FAIL=0
check() { if eval "$2"; then PASS=$((PASS + 1)); echo "  ok   $1"; else FAIL=$((FAIL + 1)); echo "  FAIL $1"; tail -n 25 "$T/out" | sed 's/^/       | /'; fi; }
mkdir -p "$T/bin"; printf '#!/bin/bash\n[ "$1" = -f ] && [ -e "$FAKE/game" ] && echo 4343 && exit 0\n[ "$2" = steam ] && [ -e "$FAKE/steam" ] && echo 4242 && exit 0\nexit 1\n' > "$T/bin/pgrep"; chmod 755 "$T/bin/pgrep"
REGTXT='WINE REGISTRY Version 2\n\n[Software\\\\Wine\\\\DllOverrides] 1793000000\n#time=1dc4e0000000000\n"atl100"="native,builtin"\n\n[Software\\\\Wine\\\\Drivers] 1793000000\n"Audio"="pulse"\n'
VDF='"UserLocalConfigStore"\n{\n\t"Software"\n\t{\n\t\t"Valve"\n\t\t{\n\t\t\t"Steam"\n\t\t\t{\n\t\t\t\t"apps"\n\t\t\t\t{\n\t\t\t\t\t"379430"\n\t\t\t\t\t{\n\t\t\t\t\t\t"LaunchOptions"\t\t"-devmode"\n\t\t\t\t\t}\n\t\t\t\t}\n\t\t\t}\n\t\t}\n\t}\n}\n'
home() { rm -rf "$T/h" "$T/fake"; H=$T/h; mkdir -p "$H" "$T/fake"; }
game() { mkdir -p "$1/$2" "$1/Engine" "$1/Data"; echo x > "$1/$2/KingdomCome.exe"; echo cache > "$1/Engine/shadercache.pak"; }
steam() { ST=$H/.local/share/Steam; G=$ST/steamapps/common/KingdomComeDeliverance; REG=$ST/steamapps/compatdata/379430/pfx/user.reg; LC=$ST/userdata/111/config/localconfig.vdf
  game "$G" Bin/Win64; mkdir -p "$(dirname "$REG")" "$(dirname "$LC")"; printf "$REGTXT" > "$REG"; printf "$VDF" > "$LC"; cp "$REG" "$T/reg0"; cp "$LC" "$T/lc0"; }
run() { env -u DISPLAY -u WAYLAND_DISPLAY HOME="$H" PATH="$T/bin:$PATH" FAKE="$T/fake" PWR_TERM=1 bash "$@" < /dev/null > "$T/out" 2>&1; RC=$?; }
I=$PKG/Install-Linux-SteamDeck.sh
has() { [ -f "$1/PlanarWaterReflections.asi" ] && cmp -s "$1/version.dll" "$PKG/install/version.dll"; }

echo "Steam:"; home; steam; run "$I"
check "installs" '[ $RC = 0 ] && has "$G/Bin/Win64" && [ -f "$G/Mods/PlanarWaterReflections/Data/PlanarWaterReflections.pak" ] && [ -f "$G/PlanarWaterReflections-Uninstall.sh" ]'
check "shader cache untouched" '[ "$(cat "$G/Engine/shadercache.pak")" = cache ] && [ ! -e "$G/Engine/shadercache.pak.original" ]'
check "prefix line and launch option" 'grep -qx "\"version\"=\"native,builtin\"" "$REG" && grep -q "WINEDLLOVERRIDES=.*version=n,b.*-devmode" "$LC"'
run "$I"; check "second run changes nothing more" '[ $RC = 0 ] && [ $(grep -c "\"version\"=" "$REG") = 1 ] && [ $(grep -o version=n,b "$LC" | wc -l) = 1 ]'
run "$G/PlanarWaterReflections-Uninstall.sh"
check "uninstall removes everything" '[ $RC = 0 ] && [ ! -e "$G/Bin/Win64/version.dll" ] && [ ! -e "$G/Bin/Win64/PlanarWaterReflections.asi" ] && [ ! -e "$G/Mods/PlanarWaterReflections" ] && [ ! -e "$G/PlanarWaterReflections-Uninstall.sh" ]'
check "prefix and launch options as before" 'cmp -s "$REG" "$T/reg0" && cmp -s "$LC" "$T/lc0"'
home; steam; touch "$T/fake/steam"; run "$I"; check "Steam running: installs, says how to set the option" '[ $RC = 0 ] && has "$G/Bin/Win64" && cmp -s "$LC" "$T/lc0" && grep -q "Launch Options, and set it to" "$T/out"'
home; steam; touch "$T/fake/game"; run "$I"; check "game running: refuses" '[ $RC = 1 ] && [ ! -e "$G/Mods" ]'
home; steam; echo other > "$G/Bin/Win64/version.dll"; run "$I"; check "foreign version.dll kept" '[ $RC = 0 ] && [ "$(cat "$G/Bin/Win64/version.dll")" = other ]'
home; steam; mkdir -p "$T/store" "$G/Mods/PlanarWaterReflections/Data"; for f in a b c; do echo mine > "$T/store/$f"; done
ln "$T/store/a" "$G/Bin/Win64/PlanarWaterReflections.asi"; ln -s "$T/store/b" "$G/PlanarWaterReflections-Uninstall.sh"; ln -s "$T/store/c" "$G/Mods/PlanarWaterReflections/Data/PlanarWaterReflections.pak"; run "$I"
check "links at the mod's places: replaced, the files behind them untouched" '[ $RC = 0 ] && [ "$(cat "$T/store/a" "$T/store/b" "$T/store/c" | tr "\n" ,)" = "mine,mine,mine," ] && has "$G/Bin/Win64" && [ ! -L "$G/PlanarWaterReflections-Uninstall.sh" ] && [ ! -L "$G/Mods/PlanarWaterReflections/Data/PlanarWaterReflections.pak" ]'
home; steam; mkdir -p "$G/Mods"; printf 'A\r\nB' > "$G/Mods/mod_order.txt"; echo x > "$G/Bin/Win64/KCDPerf.asi"; run "$I"
check "mod_order.txt gets the line" '[ "$(tr -d "\r" < "$G/Mods/mod_order.txt" | tr "\n" ,)" = "A,B,PlanarWaterReflections," ]'
run "$G/PlanarWaterReflections-Uninstall.sh"; check "uninstall leaves the loader for another plugin" '[ $RC = 0 ] && [ -e "$G/Bin/Win64/version.dll" ] && grep -q "version=n,b" "$LC" && [ "$(tr -d "\r" < "$G/Mods/mod_order.txt" | tr "\n" ,)" = "A,B," ]'

home; steam; run "$I"; mkdir -p "$ST/steamapps"; printf '"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"%s"\n\t\t"apps"\n\t\t{\n\t\t\t"379430"\t\t"1"\n\t\t}\n\t}\n\t"1"\n\t{\n\t\t"path"\t\t"/run/media/deck/GoneCard"\n\t\t"apps"\n\t\t{\n\t\t\t"379430"\t\t"1"\n\t\t}\n\t}\n}\n' "$ST" > "$ST/steamapps/libraryfolders.vdf"
run "$G/PlanarWaterReflections-Uninstall.sh"; check "a copy on an SD card that is not there now: the Steam settings stay" '[ $RC = 0 ] && grep -q "GoneCard" "$T/out" && grep -q WINEDLLOVERRIDES "$LC"'
echo "Other stores:"
home; steam; mkdir -p "$G/Mods"; printf 'PlanarWaterReflections\nB\nA' > "$G/Mods/mod_order.txt"; run "$I"; check "mod_order.txt with Linux line ends: listed once" '[ $(grep -c PlanarWater "$G/Mods/mod_order.txt") = 1 ]'
run "$G/PlanarWaterReflections-Uninstall.sh"; echo C >> "$G/Mods/mod_order.txt"; check "  after the uninstall another line can follow" '[ "$(tr -d "\r" < "$G/Mods/mod_order.txt" | tr "\n" ,)" = "B,A,C," ]'
home; steam; mkdir -p "$G/Mods/Old one/Data"; echo old > "$G/Mods/Old one/Data/PlanarWaterReflections.pak"; cp -r "$PKG" "$G/Mods/PWR new"; run "$G/Mods/PWR new/Install-Linux-SteamDeck.sh"
check "unpacked in Mods next to an older copy: refuses and names it" '[ $RC = 1 ] && grep -q "Mods/Old one" "$T/out" && [ ! -e "$G/Bin/Win64/PlanarWaterReflections.asi" ]'
rm -r "$G/Mods/Old one"; run "$G/Mods/PWR new/Install-Linux-SteamDeck.sh"; check "  without the older copy: installs" '[ $RC = 0 ] && has "$G/Bin/Win64"'
home; steam; mkdir -p "$ST/userdata/222/config"; printf '"UserLocalConfigStore"\n{\n}\n' > "$ST/userdata/222/config/localconfig.vdf"; run "$I"; check "second Steam account without settings: the first one is enough" '[ $RC = 0 ] && grep -q version=n,b "$LC" && ! grep -qi "not added" "$T/out"'
home; G="$H/Games/Heroic/Kingdom Come Deliverance"; game "$G" bin/Win64; run "$I"; check "GOG in ~/Games, lower-case bin" '[ $RC = 0 ] && has "$G/bin/Win64" && [ ! -e "$G/Bin" ] && grep -q "WINEDLLOVERRIDES with the value" "$T/out"'
run "$G/PlanarWaterReflections-Uninstall.sh"; check "  and uninstall" '[ $RC = 0 ] && [ ! -e "$G/bin/Win64/version.dll" ]'
home; G="$T/two"; rm -rf "$G"; game "$G" bin/Win64MasterMasterEpicPGO; mkdir -p "$G/bin/Win64"; cp "$G/bin/Win64MasterMasterEpicPGO/KingdomCome.exe" "$G/bin/Win64/"
run "$I" "$G"; check "Epic with a copy named Win64: the real folder" '[ $RC = 0 ] && has "$G/bin/Win64MasterMasterEpicPGO" && [ ! -e "$G/bin/Win64/PlanarWaterReflections.asi" ]'
home; G="$T/bak"; rm -rf "$G"; game "$G" Bin/Win64; cp -r "$G/Bin/Win64" "$G/Bin/Win64 - Copy"; cp -r "$G/Bin/Win64" "$G/Bin/A backup"
run "$I" "$G"; check "Win64 with backups next to it" '[ $RC = 0 ] && has "$G/Bin/Win64" && [ ! -e "$G/Bin/Win64 - Copy/PlanarWaterReflections.asi" ]'
home; G="$T/unk"; rm -rf "$G"; game "$G" Bin/SomethingNew; run "$I" "$G"; check "unknown folder name" '[ $RC = 0 ] && has "$G/Bin/SomethingNew"'
home; G="$T/drive2/KCD"; rm -rf "$G"; game "$G" Bin/Win64MasterMasterEpicPGO; mkdir -p "$H/.config/heroic/legendaryConfig/legendary"; printf '{"Eel": {"install_path": "%s", "x": 1}}' "$G" > "$H/.config/heroic/legendaryConfig/legendary/installed.json"
run "$I"; check "Epic in Heroic on another drive" '[ $RC = 0 ] && has "$G/Bin/Win64MasterMasterEpicPGO"'
rm -rf "$G/Mods"; home; run "$I" "$G/Bin"; check "folder argument: the Bin folder works too" '[ $RC = 0 ] && [ -d "$G/Mods/PlanarWaterReflections" ]'
home; steam; mkdir -p "$ST/userdata/222/config"; printf '"UserLocalConfigStore"\n{\n}\n' > "$ST/userdata/222/config/localconfig.vdf"; run "$I"; touch "$T/fake/steam" "$ST/userdata/222/config/localconfig.vdf"; run "$I"
check "  and with Steam running on a second run: already set" '[ $RC = 0 ] && grep -q "option: already set" "$T/out" && ! grep -qi "not added" "$T/out"'
home; steam; sed -i 's/"-devmode"/"WINEDLLOVERRIDES=\\"dinput8,version=n,b\\" %command%"/' "$LC"; run "$I"; check "option that lists version.dll with another file: already set" '[ $RC = 0 ] && grep -q "option: already set" "$T/out"'
home; steam; mkdir -p "$T/elsewhere"; rm -rf "$T/elsewhere/KCD"; mv "$G" "$T/elsewhere/KCD"; ln -s "$T/elsewhere/KCD" "$G"; mkdir "$T/elsewhere/Mods"; ln -s "$T/elsewhere/Mods" "$T/elsewhere/KCD/Mods"; printf 'A\r\n' > "$T/elsewhere/Mods/mod_order.txt"; run "$I"
check "linked game folder and linked Mods: installs, sets the option, lists the mod" '[ $RC = 0 ] && has "$T/elsewhere/KCD/Bin/Win64" && grep -q version=n,b "$LC" && grep -q PlanarWater "$T/elsewhere/Mods/mod_order.txt"'
run "$G"/PlanarWaterReflections-Uninstall.sh; check "  and uninstall" '[ $RC = 0 ] && [ ! -e "$T/elsewhere/Mods/PlanarWaterReflections" ] && ! grep -q PlanarWater "$T/elsewhere/Mods/mod_order.txt" && cmp -s "$LC" "$T/lc0"'; rm -rf "$T/elsewhere"
home; steam; run "$I"; chmod 555 "$G/Bin/Win64"; run "$G/PlanarWaterReflections-Uninstall.sh"; chmod 755 "$G/Bin/Win64"; check "write-protected folder: uninstall says so" '[ $RC = 1 ] && grep -q "Could not delete" "$T/out" && ! grep -q "^Done" "$T/out"'
home; G="$T/spiele/Königreich, 1"; rm -rf "$G"; game "$G" Bin/Win64MasterMasterEpicPGO; game "$T/spiele/KingdomComeDeliverance2" Bin/Win64MasterMasterEpicPGO; mkdir -p "$H/.config/heroic/legendaryConfig/legendary"
python3 -c 'import json,sys; json.dump({"A": {"install_path": sys.argv[1]}, "Eel": {"install_path": sys.argv[2]}}, open(sys.argv[3], "w"), indent=2)' "$T/spiele/KingdomComeDeliverance2" "$G" "$H/.config/heroic/legendaryConfig/legendary/installed.json"
run "$I"; check "Heroic: other letters and a comma in the path, Kingdom Come 2 next to it" '[ $RC = 0 ] && has "$G/Bin/Win64MasterMasterEpicPGO" && [ ! -e "$T/spiele/KingdomComeDeliverance2/Mods" ]'
home; run "$I" "$T/spiele/KingdomComeDeliverance2"; check "Kingdom Come 2 as argument: refuses" '[ $RC = 1 ] && [ ! -e "$T/spiele/KingdomComeDeliverance2/Mods" ]'
home; steam; run "$I"; rm "$G/PlanarWaterReflections-Uninstall.sh"; cp -r "$PKG" "$G/PWR-2.1"; rm -rf "$G/Mods" "$G/Bin/Win64/PlanarWaterReflections.asi"; run "$G/PWR-2.1/Install-Linux-SteamDeck.sh"; check "unpacked into the game folder: this copy" '[ $RC = 0 ] && has "$G/Bin/Win64"'
home; steam; run "$I"; mkdir -p "$G/Bin/Win64/plugins/sub"; echo x > "$G/Bin/Win64/plugins/sub/Other.asi"; run "$G/PlanarWaterReflections-Uninstall.sh"; check "a plugin two folders below: the loader stays" '[ $RC = 0 ] && [ -e "$G/Bin/Win64/version.dll" ] && [ ! -e "$G/Bin/Win64/PlanarWaterReflections.asi" ]'
home; steam; run "$I"; G2="$T/heroic2/KCD"; rm -rf "$G2"; game "$G2" Bin/Win64; run "$I" "$G2"; run "$G2/PlanarWaterReflections-Uninstall.sh"; check "uninstall of a second copy leaves Steam's launch option" '[ $RC = 0 ] && grep -q "version=n,b" "$LC" && [ ! -e "$G2/Bin/Win64/version.dll" ] && has "$G/Bin/Win64"'
home; steam; sed -i 's/"-devmode"/"WINEDLLOVERRIDES=\\"version=n,b\\""/' "$LC"; run "$I"; check "option without %command%: corrected" '[ $RC = 0 ] && grep -qF "version=n,b\\\" %command%" "$LC"'
home; steam; LC_ALL=C sed -i "0,/{/s//{\n\"x\"\t\t\"caf\xe9\"/" "$LC"; run "$I"; check "damaged letter in the file: option set, letter kept" '[ $RC = 0 ] && LC_ALL=C grep -aq "version=n,b" "$LC" && [ "$(LC_ALL=C tr -dc "\351" < "$LC" | wc -c)" = 1 ]'
home; steam; run "$I"; mkdir -p "$G/Bin/Win64/Scripts"; echo x > "$G/Bin/Win64/Scripts/Other.asi"; run "$G/PlanarWaterReflections-Uninstall.sh"; check "a plugin in Scripts with a capital letter: the loader stays" '[ $RC = 0 ] && [ -e "$G/Bin/Win64/version.dll" ]'
home; steam; run "$I"; G2="$T/moved/KCD"; rm -rf "$G2"; game "$G2" Bin/Win64; run "$I" "$G2"; rm "$G2/Bin/Win64/KingdomCome.exe"; run "$G2/PlanarWaterReflections-Uninstall.sh"; check "uninstaller of a broken copy leaves the other copy alone" '[ $RC = 1 ] && has "$G/Bin/Win64"'
home; steam; sed -i 's/"-devmode"/"WINEDLLOVERRIDES=\\"version=b\\" %command%"/' "$LC"; touch "$T/fake/steam"; run "$I"; check "launch options with another setting for version.dll: says that it will not load" '[ $RC = 0 ] && grep -q "that one" "$T/out"'
home; run "$I"; check "no game: says so" '[ $RC = 1 ] && grep -q "not found" "$T/out"'

echo "Shader compiler and settings:"
ms() { mkdir -p "$G/Bin/Win64Shared"; echo microsoft > "$G/Bin/Win64Shared/d3dcompiler_47.dll"; }; C=Bin/Win64/d3dcompiler_47.dll
home; steam; ms; run "$I"; check "the game's compiler is copied beside the exe" '[ $RC = 0 ] && cmp -s "$G/Bin/Win64Shared/d3dcompiler_47.dll" "$G/$C" && has "$G/Bin/Win64" && [ ! -e "$G/Bin/Win64Shared/PlanarWaterReflections.asi" ]'
run "$I"; check "  second run: already there" '[ $RC = 0 ] && grep -q "Shader compiler: already" "$T/out"'
run "$G/PlanarWaterReflections-Uninstall.sh"; check "  uninstall takes the copy away, not the game's file" '[ $RC = 0 ] && [ ! -e "$G/$C" ] && [ -e "$G/Bin/Win64Shared/d3dcompiler_47.dll" ]'
home; steam; ms; echo mine > "$G/$C"; run "$I"; run "$G/PlanarWaterReflections-Uninstall.sh"; check "another compiler beside the exe stays" '[ $RC = 0 ] && [ "$(cat "$G/$C")" = mine ]'
home; steam; ms; cp "$G/Bin/Win64Shared/d3dcompiler_47.dll" "$G/$C"; run "$I"; run "$G/PlanarWaterReflections-Uninstall.sh"; check "the same compiler, but there before the mod: stays" '[ $RC = 0 ] && [ -e "$G/$C" ]'
home; steam; mkdir -p "$G/Mods/Water, merged/Data"; echo x > "$G/Mods/Water, merged/Data/PlanarWaterReflections.pak"; echo keep > "$G/Mods/Water, merged/Data/Other.pak"; echo theirs > "$G/Mods/Water, merged/mod.manifest"; echo theirs > "$G/Mods/Water, merged/README.txt"; printf 'Water, merged\r\n' > "$G/Mods/mod_order.txt"; run "$I"
check "folder name with a comma: one copy, updated" '[ $RC = 0 ] && cmp -s "$G/Mods/Water, merged/Data/PlanarWaterReflections.pak" "$PKG/Data/PlanarWaterReflections.pak"'
run "$G/PlanarWaterReflections-Uninstall.sh"; check "  uninstall leaves the other files of a merged folder, and its line" '[ $RC = 0 ] && [ "$(cat "$G/Mods/Water, merged/mod.manifest" "$G/Mods/Water, merged/README.txt" | grep -c theirs)" = 2 ] && [ -e "$G/Mods/Water, merged/Data/Other.pak" ] && [ ! -e "$G/Mods/Water, merged/Data/PlanarWaterReflections.pak" ] && grep -q "Water, merged" "$G/Mods/mod_order.txt"'
home; steam; run "$I"; check "game without the compiler: installs and warns" '[ $RC = 0 ] && has "$G/Bin/Win64" && grep -q "IMPORTANT" "$T/out"'
home; G="$H/Games/Heroic/KCD"; game "$G" bin/win64; mkdir -p "$G/bin/win64shared"; echo microsoft > "$G/bin/win64shared/d3dcompiler_47.dll"; run "$I" "$G"; check "lower-case folders: compiler found" '[ $RC = 0 ] && [ -e "$G/bin/win64/d3dcompiler_47.dll" ]'
home; steam; echo ViewDistance=0.7 > "$G/Bin/Win64/PlanarWaterReflections.ini"; run "$I"; check "the player's settings stay on an update" '[ $RC = 0 ] && grep -q 0.7 "$G/Bin/Win64/PlanarWaterReflections.ini"'
run "$G/PlanarWaterReflections-Uninstall.sh"; check "  uninstall removes them" '[ $RC = 0 ] && [ ! -e "$G/Bin/Win64/PlanarWaterReflections.ini" ]'
echo "$PASS passed, $FAIL failed"; [ $FAIL = 0 ]
