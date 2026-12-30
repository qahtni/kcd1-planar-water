#!/usr/bin/env bash
# Builds the plugin and the shader package and packs OUT/PlanarWaterReflections-VERSION.7z (Vortex deploys it as it is into Mods/<mod>/).
# usage: release/build_release.sh GAME_FOLDER UAL_DLL UAL_LICENSE [OUT]     (version = the file VERSION, OUT = build/release)
#   GAME_FOLDER = your own Kingdom Come: Deliverance 1.9.8 (the stock water shader is read from Engine/shaders.pak)
#   UAL_DLL     = dinput8.dll of Ultimate ASI Loader v10.0.2 (Ultimate-ASI-Loader-NoPDB_x64.zip), shipped as version.dll
#   UAL_LICENSE = that project's LICENSE file (MIT)
# NOBUILD=1 packs the plugin that is already in asi/out (the tested one). .bat/.txt/.ini get CRLF; .sh stay LF.
set -euo pipefail
GAME=$1; UAL=$(realpath "$2"); LIC=$(realpath "$3")
R=$(cd "$(dirname "$0")" && pwd); ROOT=$(dirname "$R"); V=$(cat "$ROOT/VERSION"); B=$(realpath -m "${4:-$ROOT/build/release}"); ASI=$ROOT/asi/out/PlanarWaterReflections.asi
[ "$(sha256sum "$UAL" | cut -d' ' -f1)" = 57ec56390c92a18b82f58855e63c93985e254d1e29d5f75cbc28dc08f96c8a12 ] || { echo "$UAL is not dinput8.dll of Ultimate ASI Loader v10.0.2 (x64)"; exit 1; }
[ -n "${NOBUILD:-}" ] || "$ROOT/asi/build.sh" static >/dev/null 2>&1 || { echo "the plugin does not build"; exit 1; }
S=$B/PlanarWaterReflections; OUT=$B/PlanarWaterReflections-${V// /-}.7z
rm -rf "$S"; mkdir -p "$S/Data" "$S/install"
python3 "$R/make_pak.py" "$GAME" "$S/Data/PlanarWaterReflections.pak"
crlf() { sed 's/\r$//; s/$/\r/' "$1" > "$2"; }
cp "$R/mod.manifest" "$S/"; cp "$ASI" "$S/install/"; cp "$UAL" "$S/install/version.dll"; chmod 644 "$S/install/"*
crlf "$LIC" "$S/install/Ultimate-ASI-Loader-LICENSE.txt"; crlf "$ROOT/THIRD_PARTY.md" "$S/install/THIRD_PARTY.txt"; crlf "$R/PlanarWaterReflections.ini" "$S/install/PlanarWaterReflections.ini"
python3 -I - "$R" "$S" "$ASI" "$UAL" "$V" <<'PY'
import hashlib, os, re, runpy, sys
R, S, asi, ual, ver = sys.argv[1:]
render = runpy.run_path(os.path.join(R, 'kcd_render.py'))['render']
sha = lambda p: hashlib.sha256(open(p, 'rb').read()).hexdigest()
rd = lambda n: open(os.path.join(R, n), encoding='utf-8').read().replace('\r\n', '\n')
tested = rd('TESTED').strip()
v = {'ASI_SIZE': str(os.path.getsize(asi)), 'UAL_SIZE': str(os.path.getsize(ual)), 'ASI_SHA': sha(asi), 'UAL_SHA': sha(ual), 'VERSION': ver, 'TESTED': tested and ' ' + tested,
     'FINDGAME': rd('parts/findgame.bat').rstrip('\n'), 'COMMON_SH': render('pwr', rd('parts/common.sh')).rstrip('\n')}
for n in ('Install-Windows.bat', 'Uninstall-Windows.bat', 'README.txt', 'Install-Linux-SteamDeck.sh', 'Uninstall-Linux-SteamDeck.sh'):
    t = rd(n)
    for _ in range(2):   # COMMON_SH holds a placeholder itself
        t = re.sub('@(' + '|'.join(v) + ')@', lambda m: v[m[1]], t)
    left = re.findall(r'@[A-Z][A-Z_]+@', t)
    if left: sys.exit(f'{n}: unfilled {left}')
    if not n.endswith('.sh'): t = t.replace('\n', '\r\n')
    p = os.path.join(S, n); open(p, 'w', encoding='utf-8', newline='').write(t); os.chmod(p, 0o755 if n.endswith('.sh') else 0o644)
PY
for f in "$S"/*.sh; do bash -n "$f"; done
rm -f "$OUT"; (cd "$S" && 7z a -t7z -mx=9 "$OUT" . >/dev/null)
7z t "$OUT" >/dev/null; (cd "$B" && sha256sum "$(basename "$OUT")")
