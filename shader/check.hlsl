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
#include "pwr_march.hlsl"
struct I { float4 vPosWS; };
float4 main(float4 p : SV_Position) : SV_Target { I IN; IN.vPosWS = vPW + p; float3 vReflNorm = vN.xyz;
#define AMDVIEW 0
#include "pwr_mix.hlsl"
return float4(cSpecularAcc, 1); }
