#!/usr/bin/env python3
"""Planar water reflections for KCD1 water volumes (rivers, ponds): edits the stock WaterVolume.cfx.

usage: make_wr_mod.py STOCK_WaterVolume.cfx OUT.cfx [camera=plane|ocean] [debug=0|1] [ssr=keep|drop]
  camera=plane  RenderCamera=PlaneReflected: the engine mirrors about the water volume's own plane (pRE->mfGetPlane)
  camera=ocean  RenderCamera=WaterPlaneReflected: mirrors about the ocean level (needs a plugin that supplies the height)
  debug=1       the water shows only the planar reflection (no refraction, no fresnel): a test view
  debug=2       as 1, plus magenta while the engine has no mirror texture (identity matrix)
  debug=5       the reflection alone, planar only: magenta where the mirror is empty (no screen-space or cubemap fallback)
  debug=3       screen thirds: mirror texture at screen uv | lookup coordinates as colour | reflection alone
  ssr=drop      no screen-space reflection pass for these materials (saves its cost); keep = stock pass still runs

The render target uses the ocean's exact script (Water.cfx): pooled texture _RT2D_WATER_ID, one reflection per frame
(UpdateType WaterReflect). The engine gives the texture's projection as PI_TexMatrix; vertex, hull and domain stages
pass the projected coordinates (envTC) to the pixel shader, the same way Water.cfx does."""
import sys

src, dst = sys.argv[1], sys.argv[2]
opt = dict(a.split('=', 1) for a in sys.argv[3:])
camera = opt.get('camera', 'plane'); debug = int(opt.get('debug', '0')); ssr = opt.get('ssr', 'keep'); gain = opt.get('gain', '1'); blend = int(opt.get('blend', '1'))
assert camera in ('plane', 'ocean') and ssr in ('keep', 'drop')
s = open(src, newline='').read()
nl = '\r\n' if '\r\n' in s else '\n'
s = s.replace('\r\n', '\n')


def rep(old, new, count=1):
    global s
    n = s.count(old)
    assert n == count, 'expected %d of %r, found %d' % (count, old[:60], n)
    s = s.replace(old, new)


def after_line(anchor, text):
    """insert text as new line(s) after the single line that contains anchor"""
    global s
    assert s.count(anchor) == 1, 'expected 1 of %r, found %d' % (anchor, s.count(anchor))
    j = s.index('\n', s.index(anchor)) + 1
    s = s[:j] + text + s[j:]


cam = 'PlaneReflected' if camera == 'plane' else 'WaterPlaneReflected'

# 1. Render target sampler + its projection matrix.
# It goes AFTER the last stock sampler (volFogShadowSampler): declared between the stock ones it shifts their slots and the
# wave-normal texture ($WaterVolumeDDN) is then read wrongly (long streaks instead of ripples; found 11-15).
assert s.count('sampler2D volFogShadowSampler') == 1
i = s.index('sampler2D volFogShadowSampler'); j = s.index('};\n', i) + 3
s = s[:j] + """
// Planar Water Reflections: mirrored-camera render target, same script as the ocean in Water.cfx
float4x4 mPlanarReflProj : PI_TexMatrix
<
  string 'Sampler' (PlanarReflSampler)
>;

sampler2D PlanarReflSampler
<
  string Script =
      "RenderOrder=PreProcess;"
      "ProcessOrder=WaterReflection;"
      "RenderCamera=%s;"
      "RenderTarget_IDPool = _RT2D_WATER_ID;"
      "RenderTarget_Width=$ScreenSize;"
      "RenderTarget_Height=$ScreenSize;"
      "RenderTarget_UpdateType=WaterReflect;"
      "RenderDepthStencilTarget=DepthBuffer;"
      "ClearSetColor=Black;"
      "ClearSetDepth=1;"
      "ClearTarget=Color;"
      "ClearTarget=Depth;";
>
{
  Texture = $RT_2D;
  MinFilter = LINEAR;
  MagFilter = LINEAR;
  MipFilter = NONE;
  AddressU = Clamp;
  AddressV = Clamp;
};
""" % cam + ("""
// second mirror image (the one before): the plugin keeps it in pool slot 5 and cross-fades the two between updates
float4x4 mPlanarReflProjB : PI_TexMatrix
<
  string 'Sampler' (PlanarReflSamplerB)
>;

sampler2D PlanarReflSamplerB
<
  string Script =
      "RenderOrder=PreProcess;"
      "ProcessOrder=WaterReflection;"
      "RenderCamera=%s;"
      "RenderTarget_IDPool = 5;"
      "RenderTarget_Width=$ScreenSize;"
      "RenderTarget_Height=$ScreenSize;"
      "RenderTarget_UpdateType=WaterReflect;"
      "RenderDepthStencilTarget=DepthBuffer;"
      "ClearSetColor=Black;"
      "ClearSetDepth=1;"
      "ClearTarget=Color;"
      "ClearTarget=Depth;";
>
{
  Texture = $RT_2D;
  MinFilter = LINEAR;
  MagFilter = LINEAR;
  MipFilter = NONE;
  AddressU = Clamp;
  AddressV = Clamp;
};
""" % cam if blend else '') + s[j:]

# levels=D: water whose level is up to D metres from the mirror's own level uses the same mirror. The image was drawn from
# the camera mirrored at height H; for water at height z the right camera is 2(z - H) away, so the lookup is made for the
# point (x, y, 2H - z): the same pixel for anything far away, a small parallax error for near things.
levels = opt.get('levels', '0')
levels_vs = '''   { float fTg = floor(OUT.envTC.z / 2048.0); float fDz = OUT.envTC.z - fTg * 2048.0 - 512.0 - vPos.z;
     if (abs(fDz) > 0.3 && abs(fDz) < 8.0) { fDz *= LEVELSK; OUT.envTC.x += mPlanarReflProj[0][2] * fDz; OUT.envTC.y += mPlanarReflProj[1][2] * fDz; OUT.envTC.w += mPlanarReflProj[3][2] * fDz; }
     fTg = floor(OUT.envTCB.z / 2048.0); fDz = OUT.envTCB.z - fTg * 2048.0 - 512.0 - vPos.z;
     if (abs(fDz) > 0.3 && abs(fDz) < 8.0) { fDz *= LEVELSK; OUT.envTCB.x += mPlanarReflProjB[0][2] * fDz; OUT.envTCB.y += mPlanarReflProjB[1][2] * fDz; OUT.envTCB.w += mPlanarReflProjB[3][2] * fDz; } }
'''
# 2. envTC in the three interpolant structs (after vPosWS, before the optional ripplesTC, so v2f and v2f_hs match).
rep('\tfloat4 vPosWS\t\t: TEXCOORDN; \n', '\tfloat4 vPosWS\t\t: TEXCOORDN; \n\tfloat4 envTC\t\t: TEXCOORDN;\n' + ('\tfloat4 envTCB\t\t: TEXCOORDN;\n' if blend else ''), 3)

# 3. Vertex shader: projected reflection coordinates of the world position.
rep('''   OUT.vPosWS = vPos;
   OUT.vPosWS.w = IN.Position.z;
''', '''   OUT.vPosWS = vPos;
   OUT.vPosWS.w = IN.Position.z;
   OUT.envTC = mul(mPlanarReflProj, float4(vPos.xyz, 1));
''' + ('   OUT.envTCB = mul(mPlanarReflProjB, float4(vPos.xyz, 1));\n' if blend else '') + (levels_vs.replace('LEVELSK', '%.3f' % (2.0 * float(opt.get('levelsk', '1')))) if blend and float(levels) > 0 else ''))

# 4. Hull shader pass-through, domain shader interpolation (as Water.cfx does).
rep('''  OUT.vPosWS = inputPatch[uCPID].vPosWS;
''', '''  OUT.vPosWS = inputPatch[uCPID].vPosWS;
  OUT.envTC = inputPatch[uCPID].envTC;
''' + ('  OUT.envTCB = inputPatch[uCPID].envTCB;\n' if blend else ''))
after_line('TriPatch[2].vPosWS);', '  OUT.envTC = BarycentricInterp(BarycentricCoords, TriPatch[0].envTC, TriPatch[1].envTC, TriPatch[2].envTC);\n' + ('  OUT.envTCB = BarycentricInterp(BarycentricCoords, TriPatch[0].envTCB, TriPatch[1].envTCB, TriPatch[2].envTCB);\n' if blend else ''))

# 5. Pixel shader: the planar reflection replaces the stock reflection colour (both the SSREFL and the cubemap branch).
rep('''	//////////////////////////////////////////////////////////////////////////////////////////////////
	// Compute ocean fog
''', '''	// Planar Water Reflections: mirrored scene, offset by the wave normal like the stock screen-space lookup
	{
		float2 vPlanarTC = IN.envTC.xy / IN.envTC.w + vNormal.xy * ReflectionBumpScale * 0.5 * softIntersect * IN.screenProj.z;
		float4 cPlanarRT = tex2D(PlanarReflSampler, vPlanarTC);
		// the mirror pass draws no sky (cleared to black there): keep the stock reflection (screen-space or cubemap) where it is empty
		float fPlanarMask = saturate(max(cPlanarRT.r, max(cPlanarRT.g, cPlanarRT.b)) * 4096);
		// the plugin stores the mirror's water height in the matrix row behind envTC.z: water on another level keeps the stock reflection
		fPlanarMask *= saturate(3 - abs(IN.envTC.z - IN.vPosWS.z) * 6);
		cSpecularAcc = lerp(cSpecularAcc, cPlanarRT.rgb / PS_HDR_RANGE_ADAPT_MAX * RealtimeReflMul * ''' + gain + ''', fPlanarMask);
	}

	//////////////////////////////////////////////////////////////////////////////////////////////////
	// Compute ocean fog
''')

if blend:
    # two images, each with its own matrix and tag (envTC.z = height + 512 + 2048 * (weight * 12 + 16 * blur half-pixels))
    a = s.index('\t\tfloat2 vPlanarTC = '); b = s.index('fPlanarMask);\n', a) + len('fPlanarMask);\n')
    s = s[:a] + '''		float2 vPlanarBump = vNormal.xy * ReflectionBumpScale * 0.5 * softIntersect * IN.screenProj.z;
		float fTagA = floor(IN.envTC.z / 2048.0), fTagB = floor(IN.envTCB.z / 2048.0);
		float fBlurA = floor(fTagA / 16.0), fBlurB = floor(fTagB / 16.0);
		float fWA = (fTagA - fBlurA * 16.0) / 12.0, fWB = (fTagB - fBlurB * 16.0) / 12.0;
		// a small blur while two images are mixed hides their double edges (0 = the four taps fall on one point)
		float2 vBlur = PS_ScreenSize.zw * fBlurA * 0.7;
		float2 vTCA = IN.envTC.xy / IN.envTC.w + vPlanarBump, vTCB = IN.envTCB.xy / IN.envTCB.w + vPlanarBump;
		float4 cPlanarA = (tex2D(PlanarReflSampler, vTCA + vBlur) + tex2D(PlanarReflSampler, vTCA - vBlur)
			+ tex2D(PlanarReflSampler, vTCA + float2(vBlur.x, -vBlur.y)) + tex2D(PlanarReflSampler, vTCA + float2(-vBlur.x, vBlur.y))) * 0.25;
		float4 cPlanarB = (tex2D(PlanarReflSamplerB, vTCB + vBlur) + tex2D(PlanarReflSamplerB, vTCB - vBlur)
			+ tex2D(PlanarReflSamplerB, vTCB + float2(vBlur.x, -vBlur.y)) + tex2D(PlanarReflSamplerB, vTCB + float2(-vBlur.x, vBlur.y))) * 0.25;
		// the mirror pass draws no sky (cleared to black there): keep the stock reflection (screen-space or cubemap) where it is empty;
		// water on another level than the image's own keeps the stock reflection too
		float fSA = fWA * saturate(max(cPlanarA.r, max(cPlanarA.g, cPlanarA.b)) * 4096) * saturate(3 - abs(IN.envTC.z - fTagA * 2048.0 - 512.0 - IN.vPosWS.z) * 6);
		float fSB = fWB * saturate(max(cPlanarB.r, max(cPlanarB.g, cPlanarB.b)) * 4096) * saturate(3 - abs(IN.envTCB.z - fTagB * 2048.0 - 512.0 - IN.vPosWS.z) * 6);
		float4 cPlanarRT = (cPlanarA * fSA + cPlanarB * fSB) / max(fSA + fSB, 0.0001);
		float fPlanarMask = saturate(fSA + fSB);
		cSpecularAcc = lerp(cSpecularAcc, cPlanarRT.rgb / PS_HDR_RANGE_ADAPT_MAX * RealtimeReflMul * ''' + gain + ''', fPlanarMask);
''' + s[b:]

# blur=B: permanent small blur of the lookup (B = tap offset in half pixels; the mirror is half size and has no edge
# smoothing, so far leaves come out as blocks). The four taps exist already. With it the empty (sky) taps are weighted out
# of the colour and the coverage fades the mirror in, instead of dark fringes around every leaf.
# terr=T0,T1 (needs blur): the mirror pass draws far terrain almost black (its trees are beyond the mirror's view distance and
# the haze is missing), and it comes and goes with the view. Terrain pixels have alpha 1 in the mirror image (plants 0.5-0.75):
# terrain darker than T0 counts as empty (sky/screen-space fill shows instead), fading in up to T1.
terr_line = ''
if 'terr' in opt:
    t0_, t1_ = (float(v) for v in opt['terr'].split(','))
    terr_line = '\t\t\tm *= lerp(1, saturate((mx - %.4f) / %.4f), saturate((float4(t0.a, t1.a, t2.a, t3.a) - 0.8) * 10));\n' % (t0_, t1_ - t0_)
if blend and float(opt.get('blur', '0')) > 0:
    rep('float2 vBlur = PS_ScreenSize.zw * fBlurA * 0.7;', 'float2 vBlur = PS_ScreenSize.zw * (fBlurA * 0.7 + %s);' % opt['blur'])
    for X, smp, tc in (('A', 'PlanarReflSampler', 'vTCA'), ('B', 'PlanarReflSamplerB', 'vTCB')):
        a = s.index('\t\tfloat4 cPlanar%s = (tex2D(' % X); b = s.index('* 0.25;\n', a) + len('* 0.25;\n')
        s = s[:a] + '''		float4 cPlanarX = 0; float fCovX = 0;
		{
			float4 t0 = tex2D(SMP, TC + vBlur), t1 = tex2D(SMP, TC - vBlur), t2 = tex2D(SMP, TC + float2(vBlur.x, -vBlur.y)), t3 = tex2D(SMP, TC + float2(-vBlur.x, vBlur.y));
			float4 mx = float4(max(t0.r, max(t0.g, t0.b)), max(t1.r, max(t1.g, t1.b)), max(t2.r, max(t2.g, t2.b)), max(t3.r, max(t3.g, t3.b)));
			float4 m = saturate(mx * 4096);
TERRLINE			fCovX = dot(m, 0.25);
			cPlanarX = (t0 * m.x + t1 * m.y + t2 * m.z + t3 * m.w) / max(fCovX * 4, 0.0001);
		}
'''.replace('TERRLINE', terr_line).replace('cPlanarX', 'cPlanar' + X).replace('fCovX', 'fCov' + X).replace('SMP', smp).replace('TC', tc) + s[b:]
        rep('saturate(max(cPlanar%s.r, max(cPlanar%s.g, cPlanar%s.b)) * 4096)' % (X, X, X), 'fCov' + X)

if debug == 5:   # planar only: no screen-space/cubemap fallback, magenta where the mirror texture is empty
    rep('cSpecularAcc = lerp(cSpecularAcc, cPlanarRT.rgb', 'cSpecularAcc = lerp(half3(0.5, 0, 0.5), cPlanarRT.rgb')

if debug and debug != 4:   # test view: the reflection alone; debug=2 also paints magenta while the engine still passes an identity
    # matrix (no mirror texture exists yet: sGetTexMatrix returns identity, so envTC = world position with w = 1)
    extra = '''	if (abs(IN.envTC.w - 1) < 0.00001 && abs(IN.envTC.x - IN.vPosWS.x) < 0.01) cFinal = half3(1, 0, 1);
''' if debug == 2 else ''
    # debug=3: decode the lookup. Screen thirds (left to right): the mirror texture sampled straight at screen position
    # (x4 brightness: does it hold any image?), the projected coordinates as colour (r,g = uv, b = 1 if w > 0;
    # red = zero matrix, green = NaN/inf, magenta = identity), the plain debug view (reflection alone)
    if debug == 3:
        extra = '''	{
		float2 sUV = IN.screenProj.xy / IN.screenProj.w;
		float2 pUV = IN.envTC.xy / IN.envTC.w;
		half3 cDbg;
		if (all(IN.envTC == 0)) cDbg = half3(1, 0, 0);
		else if (abs(IN.envTC.w - 1) < 0.00001 && abs(IN.envTC.x - IN.vPosWS.x) < 0.01) cDbg = half3(1, 0, 1);
		else if (!(abs(pUV.x) < 1e6 && abs(pUV.y) < 1e6)) cDbg = half3(0, 1, 0);
		else cDbg = half3(frac(pUV), IN.envTC.w > 0 ? 1 : 0);
		if (sUV.x < 0.333) cFinal = tex2D(PlanarReflSampler, sUV).rgb / PS_HDR_RANGE_ADAPT_MAX * 4;
		else if (sUV.x < 0.667) cFinal = cDbg * 0.25;
	}
'''
    # at the very end, after the decal, foam and fog blends (a decal with alpha 1 would hide anything earlier)
    rep('''	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''', '''	cFinal = cSpecularAcc;
''' + extra + '''	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''')

if debug == 6:   # whole water = raw mirror texture at its own lookup position: left half alpha as grey, right half rgb x gain
    rep('''	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''', '''	{ float2 sUV6 = IN.screenProj.xy / IN.screenProj.w; float4 c6 = tex2D(PlanarReflSampler, IN.envTC.xy / IN.envTC.w);
	  cFinal = sUV6.x < 0.5 ? c6.aaa * 0.5 : c6.rgb / PS_HDR_RANGE_ADAPT_MAX * GAIN; }
	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
'''.replace('GAIN', gain))

if debug == 8:   # plane check values: r = mirror height / 100 (envTC.z), g = water vertex height / 100, b = envTC.w / 1000
    rep("""	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
""", """	cFinal = half3(saturate(IN.envTC.z * 0.01), saturate(IN.vPosWS.z * 0.01), saturate(IN.envTC.w * 0.001)) + tex2D(PlanarReflSampler, IN.envTC.xy / IN.envTC.w).rgb * 0.00001;
	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
""")

if debug == 9:   # every water pixel in the lower half of the screen shows the raw mirror image (whole image squeezed into that half, x4)
    rep('''	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''', '''	{ float2 sUV9 = IN.screenProj.xy / IN.screenProj.w; if (sUV9.y > 0.5) cFinal = tex2D(PlanarReflSampler, float2(sUV9.x, (sUV9.y - 0.5) * 2)).rgb / PS_HDR_RANGE_ADAPT_MAX * GAIN9; }
	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
'''.replace('GAIN9', gain))
if debug == 10:   # every water pixel shows the raw mirror image at its own screen position (1:1), x GAIN
    rep('''	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''', '''	{ float2 sUV10 = IN.screenProj.xy / IN.screenProj.w; cFinal = tex2D(PlanarReflSampler, sUV10).rgb / PS_HDR_RANGE_ADAPT_MAX * GAIN9; }
	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
'''.replace('GAIN9', gain))
if debug == 4:   # normal p2 picture, but the left third of the screen shows the raw mirror texture at screen position (x4)
    rep('''	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''', '''	{ float2 sUV4 = IN.screenProj.xy / IN.screenProj.w; if (sUV4.x < 0.333) cFinal = tex2D(PlanarReflSampler, sUV4).rgb / PS_HDR_RANGE_ADAPT_MAX * 4; }
	OUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;
''')

if ssr == 'drop':
    rep('''#if %SSREFL
        "TechniqueWaterRefl=WaterReflPass;"
#endif
''', '')

mirrorw = float(opt.get('mirrorw', '0.5'))   # share of the sharp mirror in the final water; the rest comes from the pass where mirror, ray hits and sky are put together
if opt.get('amd', '0') == '1':   # the mirror lookup becomes a function, used by the water itself and by the reflection pass
    a = s.index('\t\tfloat fTagA = floor('); e = 'float fPlanarMask = saturate(fSA + fSB);\n'; b = s.index(e, a) + len(e)
    body = s[a:b].replace('tex2D(PlanarReflSampler, ', 'tex2Dlod(PlanarReflSampler, float4(').replace('tex2D(PlanarReflSamplerB, ', 'tex2Dlod(PlanarReflSamplerB, float4(')
    for X in 'AB':
        for off in ('vTC%s + vBlur', 'vTC%s - vBlur', 'vTC%s + float2(vBlur.x, -vBlur.y)', 'vTC%s + float2(-vBlur.x, vBlur.y)'):
            t = 'float4(' + off % X + ')'; assert body.count(t) == 1, t; body = body.replace(t, 'float4(' + off % X + ', 0, 0))')
    s = s[:a] + '\t\tfloat4 cPlanarRT = PwrMirror(IN, vPlanarBump); float fPlanarMask = cPlanarRT.a;\n\t#if %SSREFL\n\t\tfPlanarMask *= ' + str(mirrorw) + ';   // the reflection pass has the mirror in it already\n\t#endif\n' + s[b:]
    m = 'pixout WaterPS('; assert s.count(m) == 1, s.count(m)
    i = s.index(m)
    s = s[:i] + '// Planar Water Reflections: colour of the mirror image(s) at this point of the water, a = coverage\nfloat4 PwrMirror(v2f_hs IN, float2 vPlanarBump)\n{\n' + body + '\t\treturn float4(cPlanarRT.rgb, fPlanarMask' + (' * 0' if opt.get('nomirror') == '1' else '') + ');\n}\n\n' + s[i:]
if opt.get('amd', '0') == '1':   # ray march from AMD FidelityFX SSSR + the real sky (screen, then the plugin's sky map) in place of the game's screen reflections
    # amdview=1 only ray hits (magenta: none) | 2 where the colour comes from: red hit, green sky on the screen, blue sky map, black fog colour | 3 sky map alone
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    cfi = open(os.path.join(os.path.dirname(os.path.abspath(src)), 'WaterReflectionsPass.cfi'), newline='').read().replace('\r\n', '\n')
    a = cfi.index('// Adapted from DeferredShading.cfx SSRefl'); b = cfi.index('pixout WaterReflPS(v2f_hs IN)')
    cfi = cfi[:a] + open(os.path.join(here, 'shader', 'pwr_march.hlsl')).read() + '\n' + cfi[b:]
    a = cfi.index('\t#if %TILED_SHADING_LIGHTING'); b = cfi.index('\tOUT.Color.rgb =cSpecularAcc;')
    cfi = cfi[:a] + open(os.path.join(here, 'shader', 'pwr_mix.hlsl')).read().replace('AMDVIEW', opt.get('amdview', '0')).replace('AMDGAIN', gain).replace('AMDDESAT', opt.get('desat', '0')) + cfi[b:]
    inc = '#include "WaterReflectionsPass.cfi"\n'
    assert s.count(inc) == 1
    s = s.replace(inc, '// ---- WaterReflectionsPass.cfi, inlined and changed ----\n' + cfi + '\n// ---- end of WaterReflectionsPass.cfi ----\n')
mark = int(opt.get('mark', '0'))   # mark=N: N white squares in a row on the water just below the screen centre (which test variant is loaded)
if mark:
    rep('\tOUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;\n', """\t{ float2 vMk = IN.screenProj.xy / IN.screenProj.w; float fMx = (vMk.x - 0.40) / 0.04;
\t  if (vMk.y > 0.55 && vMk.y < 0.58 && fMx >= 0 && fMx < %d && frac(fMx) < 0.6) cFinal = half3(1, 1, 1); }
\tOUT.Color.xyz =  cFinal * PS_HDR_RANGE_ADAPT_MAX;\n""" % mark)
sky = opt.get('sky', '0')   # sky=MUL (0 = off): where neither the mirror nor the screen-space pass has anything, the reflection is the sky/haze
if float(sky) > 0:          # colour of the fog model in the reflected direction, instead of the dark probe result. MUL scales it.
    import os
    cfi = open(os.path.join(os.path.dirname(os.path.abspath(src)), 'WaterReflectionsPass.cfi'), newline='').read().replace('\r\n', '\n')
    old = '\tcSpecularAcc = lerp(cSpecularAcc * EnvCubeReflMul, cSSRefl * RealtimeReflMul, saturate(cSSRefl.a));\n'
    assert cfi.count(old) == 1
    cfi = cfi.replace(old, """\t// Planar Water Reflections: no screen-space hit = open sky. The fog model's colour far away in the reflected direction
\t// stands in for the sky there (the stock fallback is the local probe, which is dark and has no sky in it).
\tfloat3 vPwrSkyVec = vReflNorm * 3000.0;
\thalf3 cPwrSky = GetVolumetricFogColorInternal(IN.vPosWS.xyz + vPwrSkyVec, vPwrSkyVec, 1, 1).rgb * """ + ('RealtimeReflMul * ' if opt.get('skyrm', '1') == '1' else '') + """%s;
\t// the fog colour is the horizon haze; higher up the sky is bluer: more colour saturation with elevation
\tcPwrSky = max(lerp(dot(cPwrSky, half3(0.3, 0.5, 0.2)), cPwrSky, 1 + %s * saturate(vReflNorm.z * 1.5)), 0);
\t// skyblue=AMT: direct blue tint (about brightness-neutral): r x 0.62^AMT, g x 0.86^AMT, b x 1.18^AMT
\tcPwrSky *= pow(half3(0.62, 0.86, 1.18), %s);
\tcSpecularAcc = lerp(cPwrSky, cSSRefl * RealtimeReflMul, saturate(cSSRefl.a)%s);
""" % (sky, opt.get('skysat', '0.9'), opt.get('skyblue', '0'), ' * 0' if opt.get('skyonly', '0') == '1' else ''))   # skyonly=1: no screen-space reflection at all, the fill everywhere the mirror is empty
    inc = '#include "WaterReflectionsPass.cfi"\n'
    assert s.count(inc) == 1
    s = s.replace(inc, '// ---- WaterReflectionsPass.cfi, inlined with the sky fill ----\n' + cfi + '\n// ---- end of WaterReflectionsPass.cfi ----\n')
if blend and float(levels) > 0:   # the height test of both images: full up to levels - 0.25 m, off at levels
    for t in ('IN.envTC.z - fTagA', 'IN.envTCB.z - fTagB'):
        o = 'saturate(3 - abs(%s * 2048.0 - 512.0 - IN.vPosWS.z) * 6)' % t
        assert s.count(o) == 1; s = s.replace(o, 'saturate((%s - abs(%s * 2048.0 - 512.0 - IN.vPosWS.z)) * 4)' % (levels, t))
s = s.replace('\n', nl)
open(dst, 'w', newline='').write(s)
print('wrote', dst, 'camera=%s debug=%d ssr=%s' % (camera, debug, ssr))
