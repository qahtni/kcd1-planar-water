#!/usr/bin/env python3
"""make_pak.py GAME_FOLDER OUT.pak: builds the mod's shader package from the player's own game files (1.9.8).
GAME_FOLDER/Engine/shaders.pak holds the stock water shader; make_wr_mod.py edits it. Nothing of the game is stored in this repository."""
import hashlib, os, subprocess, sys, tempfile, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CFX, EXT, PASS = 'Shaders/HWScripts/CryFX/WaterVolume.cfx', 'Shaders/WaterVolume.ext', 'Shaders/HWScripts/CryFX/WaterReflectionsPass.cfi'
WANT = {CFX: '0938b4a6a31cb132c5e1376f9475f750b21e341483ee843083ce6bf2c187f380', EXT: 'e7c2b799c1a7eb6877dd3abe1c092a47ace423d8def78405fe1cf8771bb75e87',
        PASS: '61a2448b547c9d02977c6b769c0392bb450afa9e2956e8a64a5756e925089b24'}
OPTIONS = 'camera=plane blend=1 blur=1 levels=1.5 amd=1 gain=2.5 desat=0.3'.split()
game, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(os.path.join(game, 'Engine', 'shaders.pak')) as z:
    stock = {n: z.read(n) for n in WANT}
for n, want in WANT.items():
    if hashlib.sha256(stock[n]).hexdigest() != want: sys.exit(n + ' is not the one of game version 1.9.8')
with tempfile.TemporaryDirectory() as t:
    a, b = os.path.join(t, 'stock.cfx'), os.path.join(t, 'mod.cfx')
    open(a, 'wb').write(stock[CFX]); open(os.path.join(t, 'WaterReflectionsPass.cfi'), 'wb').write(stock[PASS])
    subprocess.run([sys.executable, os.path.join(ROOT, 'make_wr_mod.py'), a, b, *OPTIONS], check=True, stdout=subprocess.DEVNULL, cwd=ROOT)
    cfx = open(b, 'rb').read()
with zipfile.ZipFile(out, 'w') as z:
    for name, data in ((CFX.replace('WaterVolume.', 'WaterVolumePWR.'), cfx), (EXT.replace('WaterVolume.', 'WaterVolumePWR.'), stock[EXT])):
        i = zipfile.ZipInfo(name, (2026, 12, 30, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, data)
