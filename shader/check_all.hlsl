float4 PS_NearFarClipDist, PS_HPosScale; float4x4 mViewProj; float RealtimeReflMul; float4 vPW; float4 vN;
#define PS_HDR_RANGE_ADAPT_MAX 32
#define half3 HALF3
#define half4 HALF4
#define HALF3 half3
Texture2D tx : register(t0); SamplerState sm : register(s0); static int RefractionHalfResSampler = 0;
float4 tex2Dlod(int s, float4 c) { return tx.SampleLevel(sm, c.xy, c.w); }
float4 GetVolumetricFogColorInternal(float3 a, float3 b, float c, float d) { return float4(a, 1); }
#undef half3
#undef half4
// Planar Water Reflections: ray march and hit test from AMD FidelityFX SSSR (ffx_sssr.h, commit 34dcacd), changed: reversed depth only, no wave
// instruction (D3D11), rays go on behind thin objects, thickness grows with distance, the ray starts at the water surface instead of the depth buffer.
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved. MIT licence, full text in THIRD_PARTY.md.
Texture2D<float4> PwrPyramid : register(t41);   // from the plugin: nearest depth per block, 7 levels
Texture2D<float4> PwrSkyMap : register(t42);    // from the plugin: sky by direction, 256 x 64; row 64 = picture size

float PwrDeviceZ(float w) { return PS_NearFarClipDist.x * (PS_NearFarClipDist.y - w) / (w * (PS_NearFarClipDist.y - PS_NearFarClipDist.x)); }
float PwrMetres(float z) { return PS_NearFarClipDist.x * PS_NearFarClipDist.y / (z * (PS_NearFarClipDist.y - PS_NearFarClipDist.x) + PS_NearFarClipDist.x); }
float PwrBorder(float2 uv) { float2 b = smoothstep(0, float2(0.04, 0.07), uv) * (1 - smoothstep(1 - float2(0.04, 0.07), 1, uv)); return b.x * b.y; }

// sky by direction; a = 0 when no sky has been seen for long
float4 PwrSky(float3 r)
{
	float2 q = float2(atan2(r.y, r.x) / 6.2831853 + 0.5, asin(saturate(r.z)) / 1.5707963) * float2(256, 64) - 0.5;
	float2 f = frac(q); int2 p = int2(floor(q));
	int x0 = (p.x + 256) % 256, x1 = (p.x + 257) % 256, y0 = clamp(p.y, 0, 63), y1 = clamp(p.y + 1, 0, 63);
	return lerp(lerp(PwrSkyMap.Load(int3(x0, y0, 0)), PwrSkyMap.Load(int3(x1, y0, 0)), f.x), lerp(PwrSkyMap.Load(int3(x0, y1, 0)), PwrSkyMap.Load(int3(x1, y1, 0)), f.x), f.y);
}

// P = point on the water, R = reflected direction. Returns the hit (uv, 0, confidence); sky = (uv, 0, confidence) of the sky on the screen in that direction
float4 PwrMarch(float3 P, float3 R, out float4 sky)
{
	sky = 0;
	const float2 size = PwrSkyMap.Load(int3(0, 64, 0)).xy; if (size.x < 1) return 0;
	const float4 c0 = mul(mViewProj, float4(P, 1)), cd = mul(mViewProj, float4(R, 0));
	const float2 hv = float2(0.5, -0.5);
	if (cd.w > 0.001) {   // the open sky at the end of the ray
		const float2 e = cd.xy / cd.w * hv + 0.5;
		if (all(e > 0) && all(e < 1) && PwrPyramid.Load(int3(int2(e * size) >> 2, 2)).x <= 0) sky = float4(e, 0, PwrBorder(e));
	}
	const float len = cd.w < 0 ? min(1, 0.5 * c0.w / -cd.w) : max(1, 0.1 * c0.w);
	const float4 c1 = c0 + cd * len;
	const float3 origin = float3(c0.xy / c0.w * hv + 0.5, PwrDeviceZ(c0.w));
	float3 direction = float3(c1.xy / c1.w * hv + 0.5, PwrDeviceZ(c1.w)) - origin;
	const float scale = max(abs(direction.x), abs(direction.y)); if (!(scale > 1e-9)) return 0;
	direction /= scale;
	const float3 inv_direction = float3(direction.x != 0 ? 1 / direction.x : 3.4e38, direction.y != 0 ? 1 / direction.y : 3.4e38, direction.z != 0 ? 1 / direction.z : 3.4e38);
	int mip = 0, i = 0; float2 res = size, res_inv = 1 / size;
	const float2 uv_offset = float2(direction.x < 0 ? -0.005 : 0.005, direction.y < 0 ? -0.005 : 0.005) / size;
	const float2 floor_offset = float2(direction.x < 0 ? 0 : 1, direction.y < 0 ? 0 : 1);
	float current_t; float3 position;
	{ const float2 t = ((floor(res * origin.xy) + floor_offset) * res_inv + uv_offset - origin.xy) * inv_direction.xy; current_t = min(t.x, t.y); position = origin + current_t * direction; }
	const float thick = 0.3 + 0.04 * c0.w;
	bool out_of_view = false;
	[loop] while (i < 96 && mip >= 0)
	{
		if (any(position.xy < 0) || any(position.xy >= 1) || position.z <= 0) { out_of_view = true; break; }
		const float2 mp = res * position.xy;
		const float surface_z = PwrPyramid.Load(int3(int2(mp), mip)).x;
		bool behind = false;
		if (mip == 0 && surface_z >= position.z)   // under the surface: go on when far behind it
			behind = PwrMetres(position.z) - PwrMetres(surface_z) > thick || all(abs(position.xy - origin.xy) * size < 2);
		// AMD's step: to the edge of the cell or to its depth, whichever comes first
		const float2 xy_plane = (floor(mp) + floor_offset) * res_inv + uv_offset;
		float3 t = (float3(xy_plane, surface_z) - origin) * inv_direction;
		t.z = direction.z < 0 && !behind ? t.z : 3.4e38;
		const float t_min = min(min(t.x, t.y), t.z);
		const bool above = surface_z < position.z || behind;
		const bool skipped = t_min != t.z && above;
		current_t = above ? t_min : current_t;
		position = origin + current_t * direction;
		const int go = skipped ? (behind || mip >= 6 ? 0 : 1) : -1;
		mip += go; res *= go > 0 ? 0.5 : go < 0 ? 2 : 1; res_inv *= go > 0 ? 2 : go < 0 ? 0.5 : 1;
		++i;
	}
	if (out_of_view || mip >= 0) return 0;
	const float2 h = position.xy; if (any(h < 0) || any(h >= 1) || all(abs(h - origin.xy) * size < 2)) return 0;
	const float hz = PwrPyramid.Load(int3(int2(h * size), 0)).x; if (hz <= 0) return 0;
	const float hd = PwrMetres(hz);
	float conf = 1 - smoothstep(0, 0.3 + 0.04 * hd, abs(hd - PwrMetres(position.z)));
	return float4(h, 0, conf * PwrBorder(h));
}

struct I { float4 vPosWS; };
float4 main(float4 p : SV_Position) : SV_Target { I IN; IN.vPosWS = vPW + p; float3 vReflNorm = vN.xyz;
#define AMDVIEW 0
	// Planar Water Reflections: ray hit on the screen > sky on the screen > remembered sky > fog colour. All are colours of the game's own picture
	// (the fog colour only stands in until some sky has been seen), so they fit each other and the mirror; the sun's own shine is added later.
	half3 cSpecularAcc;
	{
		float4 vSkyAt; const float4 vHit = PwrMarch(IN.vPosWS.xyz, vReflNorm, vSkyAt);
		const float3 vFar = vReflNorm * 3000.0;
		float3 cFog = GetVolumetricFogColorInternal(IN.vPosWS.xyz + vFar, vFar, 1, 1).rgb * pow(float3(0.62, 0.86, 1.18), 0.9);
		const float4 cMap = PwrSky(vReflNorm);
		float3 c = lerp(cFog, cMap.rgb / PS_HDR_RANGE_ADAPT_MAX, cMap.a);
		const float3 cScr = tex2Dlod(RefractionHalfResSampler, float4(vSkyAt.xy * PS_HPosScale.xy, 0, 0)).rgb / PS_HDR_RANGE_ADAPT_MAX;
		c = lerp(c, min(cScr, dot(c, 1) * 4 + 0.001), vSkyAt.w);
		const float3 cHit = tex2Dlod(RefractionHalfResSampler, float4(vHit.xy * PS_HPosScale.xy, 0, 0)).rgb / PS_HDR_RANGE_ADAPT_MAX;
		c = lerp(c, cHit, vHit.w);
		if (AMDVIEW == 1) c = lerp(float3(0.5, 0, 0.5), cHit, vHit.w);
		if (AMDVIEW == 2) c = 0.3 * lerp(lerp(lerp(float3(0, 0, 0), float3(0, 0, 1), cMap.a), float3(0, 1, 0), vSkyAt.w), float3(1, 0, 0), vHit.w);
		if (AMDVIEW == 3) c = cMap.rgb / PS_HDR_RANGE_ADAPT_MAX;
		cSpecularAcc = c * RealtimeReflMul;
	}

return float4(cSpecularAcc, 1); }
