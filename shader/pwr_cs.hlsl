// Planar Water Reflections: compute shaders the plugin runs right before the game's water reflection pass.
//  copy_cs, half_cs  depth pyramid for the ray march. The depth buffer is reversed (near = 1, sky = 0): every level keeps the nearest, i.e. the largest value.
//  sky_cs            remembers the sky seen on the screen in a map by direction (x = compass direction, y = height above the horizon, 0..90 degrees)
//  pull_cs, push_cs  fill the parts of the map never seen from their surroundings; last_cs writes the finished map plus one row with the picture size
cbuffer C : register(b0) { float4 X, Y, W; float4 S; float4 K; };   // X Y W: direction -> clip x, y, w; S = picture size, first level size of the map; K = weight kept, new share, 0, 0
Texture2D<float4> a : register(t0); Texture2D<float4> b : register(t1); Texture2D<float4> c : register(t2);
RWTexture2D<float> d1 : register(u0); RWTexture2D<float4> d4 : register(u0);
static const float PI = 3.14159265;
[numthreads(8, 8, 1)] void copy_cs(uint3 id : SV_DispatchThreadID) { d1[id.xy] = a.Load(int3(id.xy, 0)).x; }
[numthreads(8, 8, 1)] void half_cs(uint3 id : SV_DispatchThreadID)
{
	const int2 p = id.xy * 2;
	d1[id.xy] = max(max(a.Load(int3(p, 0)).x, a.Load(int3(p + int2(1, 0), 0)).x), max(a.Load(int3(p + int2(0, 1), 0)).x, a.Load(int3(p + int2(1, 1), 0)).x));
}
// a = pyramid, b = scene picture, c = map so far (colour x weight, weight)
[numthreads(8, 8, 1)] void sky_cs(uint3 id : SV_DispatchThreadID)
{
	float4 o = c.Load(int3(id.xy, 0)), n = 0; o = o.a > 0 && o.a <= 1 && dot(o.rgb, 1) < 1e6 ? o : 0;
	[unroll] for (int i = 0; i < 4; i++) {
		const float2 q = (id.xy + float2(i & 1, i >> 1) * 0.5 + 0.25) / S.zw;
		float s, co, se, ce; sincos((q.x - 0.5) * 2 * PI, s, co); sincos(q.y * 0.5 * PI, se, ce);
		const float3 r = float3(co * ce, s * ce, se); const float w = dot(W.xyz, r); if (w <= 0.05) continue;
		const float2 uv = float2(dot(X.xyz, r), dot(Y.xyz, r)) / w * float2(0.5, -0.5) + 0.5;
		if (any(uv < 0.015) || any(uv > 0.985)) continue;
		const int2 p = int2(uv * S.xy); if (a.Load(int3(p >> 3, 3)).x > 0) continue;            // the whole 8 x 8 block has to be sky
		const float3 v = b.Load(int3(p, 0)).rgb; const float l = dot(v, float3(0.3, 0.5, 0.2)); if (!(l >= 0 && l < 1e5)) continue;
		n += float4(v, 1) / (1 + l);                                                              // the sun's disc does not take over
	}
	if (n.a > 0) { n.rgb /= n.a; const float k = max(K.y, 1 - o.a); const float3 m = o.a > 0 ? o.rgb / o.a : n.rgb; d4[id.xy] = float4(lerp(m, n.rgb, k), 1); }
	else d4[id.xy] = o * K.x;
}
[numthreads(8, 8, 1)] void pull_cs(uint3 id : SV_DispatchThreadID)
{
	const int2 p = id.xy * 2; uint w, h; a.GetDimensions(w, h); const int y1 = min(p.y + 1, (int)h - 1);
	d4[id.xy] = (a.Load(int3(p, 0)) + a.Load(int3(p.x + 1, p.y, 0)) + a.Load(int3(p.x, y1, 0)) + a.Load(int3(p.x + 1, y1, 0))) * 0.25;
}
float4 coarse(int2 id)   // b between its texels; it wraps around in x
{
	uint w, h; b.GetDimensions(w, h); const float2 q = (id + 0.5) * 0.5 - 0.5, f = frac(q); const int2 p = int2(floor(q));
	const int x0 = (p.x + w) % w, x1 = (p.x + 1 + w) % w, y0 = clamp(p.y, 0, (int)h - 1), y1 = clamp(p.y + 1, 0, (int)h - 1);
	return lerp(lerp(b.Load(int3(x0, y0, 0)), b.Load(int3(x1, y0, 0)), f.x), lerp(b.Load(int3(x0, y1, 0)), b.Load(int3(x1, y1, 0)), f.x), f.y);
}
[numthreads(8, 8, 1)] void push_cs(uint3 id : SV_DispatchThreadID) { const float4 v = a.Load(int3(id.xy, 0)); d4[id.xy] = v + (1 - v.a) * coarse(id.xy); }
[numthreads(8, 8, 1)] void last_cs(uint3 id : SV_DispatchThreadID)
{
	if (id.y >= (uint)S.w) { d4[id.xy] = float4(S.xy, 0, 1); return; }
	float4 v = a.Load(int3(id.xy, 0)); v += (1 - v.a) * coarse(id.xy); d4[id.xy] = float4(v.rgb / max(v.a, 1e-6), saturate(v.a * 60));
}
// how much of each water surface is in view: a = depth buffer, 320 x 180 rays against up to 8 level surfaces; the counts are read back by the plugin,
// which draws no mirror for water hidden behind hills, walls or trees
cbuffer V : register(b0) { float4 VX, VY, VW; float4 Cam; float4 Dz; float4 Box[16]; };   // ray = VW + x VX + y VY (length 1 along the view); Cam = place, number of surfaces; Dz = depth is Dz.x / distance - Dz.y, shift inside the grid; Box = min x y, max x y; height
RWTexture2D<uint> cnt : register(u0);
[numthreads(8, 8, 1)] void vis_cs(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= 320 || id.y >= 180) return;
	uint w, h; a.GetDimensions(w, h); const float2 uv = (id.xy + Dz.zw) / float2(320, 180);
	const float scene = a.Load(int3(uv * float2(w, h), 0)).x; const float3 r = VW.xyz + (uv.x * 2 - 1) * VX.xyz + (1 - uv.y * 2) * VY.xyz;
	if (r.z >= -1e-6) return;
	for (int i = 0; i < (int)Cam.w; i++) {
		const float t = (Box[i * 2 + 1].x - Cam.z) / r.z; const float2 p = Cam.xy + t * r.xy;
		if (t > 0 && all(p > Box[i * 2].xy - 1) && all(p < Box[i * 2].zw + 1) && (Dz.x / t - Dz.y) * 1.003 > scene) InterlockedAdd(cnt[int2(i, 0)], 1);
	}
}
