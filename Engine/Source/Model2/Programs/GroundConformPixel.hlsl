// SPDX-License-Identifier: GPL-3.0-or-later
// Ground conform, composite pass (ps_3_0; see Engine/Source/Model2/M2GroundConform.h). Every pixel of the search
// volume reconstructs the terrain spot behind it from the scene depth, projects that spot into the effect's
// top-down texture and blends the texel over the scene. Steep surfaces and points near the ends of the search range
// are weighted down so walls and legs inside the volume stay clean.

// Constants, filled by PixelRows in M2GroundConform.cpp.
float4 DepthRow : register(c20); // range = x / (depth - y); zw = 1 / render size
float4 Frame[3] : register(c21); // camera space to (u, v, h)
float4 Up : register(c24); // xyz = effect z axis in camera space
float4 Fades : register(c25); // x, y = slope ramp start and inverse span; z = inverse end span; w = composite mode

sampler2D Target : register(s0);
sampler2D SceneDepth : register(s13);

static const float SKY_DEPTH = 0.9999;
static const float MODE_ADD = 0.5;
static const float MODE_OVER = 1.5;

float3 TerrainPoint(float2 pixel, float3 ray)
{
    float depth = tex2Dlod(SceneDepth, float4((pixel + 0.5) * DepthRow.zw, 0, 0)).x;
    clip(SKY_DEPTH - depth);
    float range = DepthRow.x / (depth - DepthRow.y);
    return ray * (range / ray.z);
}

float3 EffectSpace(float3 spot)
{
    float4 p = float4(spot, 1.0);
    return float3(dot(Frame[0], p), dot(Frame[1], p), dot(Frame[2], p));
}

float Weight(float3 spot, float height)
{
    float3 slopeNormal = normalize(cross(ddx(spot), ddy(spot)));
    float flatness = abs(dot(slopeNormal, Up.xyz));
    float slopeWeight = saturate((flatness - Fades.x) * Fades.y);
    float endWeight = saturate((1.0 - abs(height)) * Fades.z);
    return slopeWeight * endWeight;
}

float4 Composite(float4 texel, float weight)
{
    if (Fades.w < MODE_ADD)
        return float4(texel.rgb * weight, 0.0);
    // The offscreen draw multiplied alpha by itself (SrcAlpha on the alpha channel too); undo that.
    float alpha = Fades.w < MODE_OVER ? sqrt(texel.a) : texel.a;
    return float4(texel.rgb, alpha) * weight;
}

float4 main(float2 pixel : VPOS, float3 ray : TEXCOORD0) : COLOR0
{
    float3 terrain = TerrainPoint(pixel, ray);
    float3 uvh = EffectSpace(terrain);
    clip(float4(uvh.xy, 1.0 - uvh.xy));
    clip(1.0 - abs(uvh.z));
    float4 texel = tex2Dlod(Target, float4(uvh.xy, 0, 0));
    return Composite(texel, Weight(terrain, uvh.z));
}
