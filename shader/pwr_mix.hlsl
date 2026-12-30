	// Planar Water Reflections: ray hit on the screen > mirror > sky on the screen > remembered sky > fog colour. All are colours of the game's own picture
	// (the fog colour only stands in until some sky has been seen), so they fit each other and the mirror; the sun's own shine is added later.
	half3 cSpecularAcc;
	{
		const float3 vPwrR = -vReflNorm;   // the game's vector starts at the water's far side: this one points away from the camera and up
		float4 vSkyAt; const float4 vHit = PwrMarch(IN.vPosWS.xyz, vPwrR, vSkyAt);
		const float3 vFar = vPwrR * 3000.0;
		float3 cFog = GetVolumetricFogColorInternal(IN.vPosWS.xyz + vFar, vFar, 1, 1).rgb * pow(float3(0.62, 0.86, 1.18), 0.9);
		const float4 cMap = PwrSky(vPwrR);
		float3 c = lerp(cFog, cMap.rgb / PS_HDR_RANGE_ADAPT_MAX, cMap.a);
		const float3 cScr = tex2Dlod(RefractionHalfResSampler, float4(vSkyAt.xy * PS_HPosScale.xy, 0, 0)).rgb / PS_HDR_RANGE_ADAPT_MAX;
		c = lerp(c, min(cScr, dot(c, 1) * 4 + 0.001), vSkyAt.w);
		c = lerp(c, dot(c, float3(0.3, 0.5, 0.2)), AMDDESAT);   // the picture's tone curve turns a dimmed sky more violet than the sky itself
		{ const float4 cMir = PwrMirror(IN, 0); c = lerp(c, cMir.rgb / PS_HDR_RANGE_ADAPT_MAX, cMir.a); }
		const float3 cHit = tex2Dlod(RefractionHalfResSampler, float4(vHit.xy * PS_HPosScale.xy, 0, 0)).rgb / PS_HDR_RANGE_ADAPT_MAX;
		c = lerp(c, cHit, vHit.w);
		if (AMDVIEW == 1) c = lerp(float3(0.5, 0, 0.5), cHit, vHit.w);
		if (AMDVIEW == 2) c = 0.3 * lerp(lerp(lerp(float3(0, 0, 0), float3(0, 0, 1), cMap.a), float3(0, 1, 0), vSkyAt.w), float3(1, 0, 0), vHit.w);
		if (AMDVIEW == 3) c = cMap.rgb / PS_HDR_RANGE_ADAPT_MAX;
		if (AMDVIEW >= 4) {   // raw inputs, squeezed into the water in the lower half of the screen
			const float2 q = IN.screenProj.xy / IN.screenProj.w, u = float2(q.x, saturate((q.y - 0.58) / 0.42)); const float2 sz = PwrSkyMap.Load(int3(0, 64, 0)).xy;
			const float z = PwrPyramid.Load(int3(int2(u * sz), 0)).x, m = PwrMetres(z), g = GetLinearDepthScaled(sceneDepthSampler, u);
			if (AMDVIEW == 4) c = z <= 0 ? float3(0, 0, 1) : float3(frac(m / 50), m / g * 0.5, 0);           // green 0.5 = both depths agree, blue = sky
			if (AMDVIEW == 5) { const float4 k = PwrSkyMap.Load(int3(int2(u * float2(256, 64)), 0)); c = lerp(float3(0.5, 0, 0), k.rgb / PS_HDR_RANGE_ADAPT_MAX, k.a); }
			if (AMDVIEW == 6) c = vHit.w > 0.1 ? float3(frac(vHit.x * 10) > 0.5, frac(vHit.y * 10) > 0.5, vHit.y > 0.5) * 0.3 : 0.05;
			if (AMDVIEW == 10) { const float4 cd = mul(mViewProj, float4(vPwrR, 0)); const float2 e = cd.xy / cd.w * float2(0.5, -0.5) + 0.5; c = float3(frac(e.x * 10) > 0.5, frac(e.y * 10) > 0.5, cd.w > 0) * 0.3; if (any(e < 0) || any(e > 1)) c = 0.05; }
			if (AMDVIEW >= 12) {   // mirror / ray hit (12 colour ratio x 0.25, 13 hit x 4, 14 mirror x 4); steps 0.05 .. 1 along the bottom to read the picture
				const float3 cm = tex2Dlod(PlanarReflSampler, float4(IN.envTC.xy / IN.envTC.w, 0, 0)).rgb / PS_HDR_RANGE_ADAPT_MAX;
				c = AMDVIEW == 12 ? cm / max(cHit, 1e-5) * 0.25 : AMDVIEW == 13 ? cHit * 4 : cm * 4; if (vHit.w < 0.9 || dot(cm, 1) < 1e-5) c = float3(1, 0, 1);
				if (q.y > 0.9) c = floor(q.x * 20 + 1) / 20;
			}
			if (AMDVIEW == 11) c = vSkyAt.w;
			if (AMDVIEW == 7) { const float4 k = mul(mViewProj, float4(IN.vPosWS.xyz, 1)); c = float3(abs(k.xy / k.w * float2(0.5, -0.5) + 0.5 - q) * 20, abs(k.w - IN.screenProj.w)); }
			if (AMDVIEW == 8) c = tex2Dlod(RefractionHalfResSampler, float4(u, 0, 0)).rgb / PS_HDR_RANGE_ADAPT_MAX;
			if (AMDVIEW == 9) { c = floor(q.x * 20 + 1) / 20; if (q.y < 0.8) c = RealtimeReflMul; }
			cSpecularAcc = c;
		} else
		cSpecularAcc = c * RealtimeReflMul * AMDGAIN;
	}
