// SPDX-License-Identifier: GPL-3.0-or-later
// The vertex programs (vs_3_0) of retail's edge-fade batches (Engine/Source/Model2/M2EdgeFadeDraw.h), ported from
// wxl-modern-m2 programs/ModelFade.hlsl: the client's own Diffuse_T1, Diffuse_T1_T2 and Diffuse_Env (skinning by 0, 1
// or 4 bone influences, the sun's and local lights, fog, shadow coordinates), with the batch's colour faded toward its
// silhouette. The pixel programs are the client's.
//
// Defines, from the client's permutation (vertex = lit + 2 * (local lights + 5 * (influences + 3 * shadow))):
//   KIND       0: one texture coordinate set (Diffuse_T1), 1: two sets (Diffuse_T1_T2), 2: the one texture on the
//              environment sphere (Diffuse_Env, which feeds the same pixel programs as Diffuse_T1, so its outputs match)
//   LIT        1: the sun lights the vertex by its normal
//   LIGHTS     0 to 4 local lights besides the sun (lit vertices only)
//   INFLUENCES 0, 1 or 2 (none, one bone index, four weights and indices)
//   SHADOW     0, 1 (one shadow map), 2 (three)

float4 Projection[4] : register(c2);
float4 TextureRows[4] : register(c6);
float4 Ambient : register(c10);
float4 SunColor : register(c11);
float4 SunDirection : register(c12);
float4 LightColor[4] : register(c17);
float4 LightPosition[4] : register(c21);
float4 Attenuation0 : register(c25);  // a light's constant, linear and quadratic terms: one component each
float4 Attenuation1 : register(c26);
float4 Attenuation2 : register(c27);
float4 Diffuse : register(c28);
float4 Emissive : register(c29);
float4 FogRow : register(c30);
float4 Bones[192] : register(c31);    // three rows a bone
float4 ShadowRows[12] : register(c224);

// x the |N.V| the fade starts at, y one over the span to full opacity, z the exponent (M2EdgeFadeRule::Rows).
float4 EdgeFade : register(c240);
// x the alpha's share of the fade, y the colour's (toward black), by the batch's blend. c241 is ParticleNormal's.
float4 EdgeShare : register(c242);

#if KIND == 1
#define VIEW_POSITION TEXCOORD2
#define VIEW_NORMAL TEXCOORD3
#define SHADOW_0 TEXCOORD4
#define SHADOW_1 TEXCOORD5
#define SHADOW_2 TEXCOORD6
#else
#define VIEW_POSITION TEXCOORD1
#define VIEW_NORMAL TEXCOORD2
#define SHADOW_0 TEXCOORD3
#define SHADOW_1 TEXCOORD4
#define SHADOW_2 TEXCOORD5
#endif

struct VertexIn
{
    float4 position : POSITION;
#if INFLUENCES == 2
    float4 weights : BLENDWEIGHT;
#endif
#if INFLUENCES >= 1
    float4 indices : BLENDINDICES;
#endif
    float3 normal : NORMAL;
    float2 uv0 : TEXCOORD0;
#if KIND == 1
    float2 uv1 : TEXCOORD1;
#endif
};

struct VertexOut
{
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 t0 : TEXCOORD0;
#if KIND == 1
    float2 t1 : TEXCOORD1;
#endif
#if SHADOW >= 1
    float3 viewPosition : VIEW_POSITION;
    float3 viewNormal : VIEW_NORMAL;
#if SHADOW == 1
    float3 shadow : SHADOW_0;
#else
    float4 shadow0 : SHADOW_0;
    float4 shadow1 : SHADOW_1;
    float4 shadow2 : SHADOW_2;
#endif
#endif
    float fog : FOG;
};

VertexOut main(VertexIn input)
{
    VertexOut o;

    // The bone matrix's three rows, blended by the vertex's influences.
    float4 rowX, rowY, rowZ;
#if INFLUENCES == 0
    rowX = Bones[0];
    rowY = Bones[1];
    rowZ = Bones[2];
#elif INFLUENCES == 1
    int3 at = (int3)(input.indices.x * 3.0 + float3(0, 1, 2));
    rowX = Bones[at.x];
    rowY = Bones[at.y];
    rowZ = Bones[at.z];
#else
    int4 at = (int4)(input.indices * 3.0);
    rowX = input.weights.x * Bones[at.x] + input.weights.y * Bones[at.y] + input.weights.z * Bones[at.z] + input.weights.w * Bones[at.w];
    rowY = input.weights.x * Bones[at.x + 1] + input.weights.y * Bones[at.y + 1] + input.weights.z * Bones[at.z + 1] + input.weights.w * Bones[at.w + 1];
    rowZ = input.weights.x * Bones[at.x + 2] + input.weights.y * Bones[at.y + 2] + input.weights.z * Bones[at.z + 2] + input.weights.w * Bones[at.w + 2];
#endif

    float4 view = float4(dot(rowX, input.position), dot(rowY, input.position), dot(rowZ, input.position), 1.0);
    o.position = float4(dot(Projection[0], view), dot(Projection[1], view), dot(Projection[2], view), dot(Projection[3], view));

    float3 normal = normalize(float3(dot(rowX.xyz, input.normal), dot(rowY.xyz, input.normal), dot(rowZ.xyz, input.normal)));

#if LIT
    float3 light = saturate(dot(-SunDirection.xyz, normal)) * Ambient.xyz + SunColor.xyz;
    float attenuation0[4] = {Attenuation0.x, Attenuation0.y, Attenuation0.z, Attenuation0.w};
    float attenuation1[4] = {Attenuation1.x, Attenuation1.y, Attenuation1.z, Attenuation1.w};
    float attenuation2[4] = {Attenuation2.x, Attenuation2.y, Attenuation2.z, Attenuation2.w};
    [unroll] for (int i = 0; i < LIGHTS; ++i)
    {
        float3 toLight = LightPosition[i].xyz - view.xyz;
        float squared = dot(toLight, toLight);
        float inverse = rsqrt(squared);
        float strength = 1.0 / (attenuation0[i] + attenuation1[i] * squared * inverse + attenuation2[i] * squared);
        light += LightColor[i].xyz * (strength * max(dot(toLight, normal) * inverse, 0.0));
    }
    light = saturate(light);
    o.color = saturate(Diffuse * float4(light, 1.0) + Emissive);
#else
    o.color = saturate(Diffuse + Emissive);
#endif

    // The edge fade: how squarely the surface faces the eye, ramped from the start to full opacity.
    float3 fromEye = normalize(view.xyz);
    float edge = pow(saturate((abs(dot(normal, -fromEye)) - EdgeFade.x) * EdgeFade.y), EdgeFade.z);
    o.color.w *= lerp(1.0, edge, EdgeShare.x);
    o.color.xyz *= lerp(1.0, edge, EdgeShare.y);

#if KIND == 2
    float3 mirrored = 2.0 * dot(-fromEye, normal) * -normal - fromEye;
    mirrored.z += 1.0;
    o.t0 = mirrored.xy * rsqrt(dot(mirrored, mirrored)) * 0.5 + 0.5;
#else
    float3 coords0 = float3(input.uv0, 1.0);
    o.t0 = float2(dot(TextureRows[0].xyw, coords0), dot(TextureRows[1].xyw, coords0));
#endif
#if KIND == 1
    float3 coords1 = float3(input.uv1, 1.0);
    o.t1 = float2(dot(TextureRows[2].xyw, coords1), dot(TextureRows[3].xyw, coords1));
#endif

    o.fog = min(pow(max(view.z * FogRow.x + FogRow.y, 0.0), FogRow.z), 1.0);

#if SHADOW >= 1
    o.viewPosition = view.xyz;
    o.viewNormal = normal;
#if SHADOW == 1
    o.shadow = float3(dot(view, ShadowRows[0]), dot(view, ShadowRows[1]), dot(view, ShadowRows[2]));
#else
    o.shadow0 = float4(dot(view, ShadowRows[0]), dot(view, ShadowRows[1]), dot(view, ShadowRows[2]), dot(view, ShadowRows[9]));
    o.shadow1 = float4(dot(view, ShadowRows[3]), dot(view, ShadowRows[4]), dot(view, ShadowRows[5]), dot(view, ShadowRows[10]));
    o.shadow2 = float4(dot(view, ShadowRows[6]), dot(view, ShadowRows[7]), dot(view, ShadowRows[8]), dot(view, ShadowRows[11]));
#endif
#endif
    return o;
}
