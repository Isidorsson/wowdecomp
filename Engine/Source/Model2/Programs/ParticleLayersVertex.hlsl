// SPDX-License-Identifier: GPL-3.0-or-later
// The vertex programs (vs_3_0) of particles of several textures (Engine/Source/Model2/M2ParticleLayers.h), ported from
// wxl-modern-m2 programs/ParticleVertex.hlsl (dev d63e6d52): the client's own particle programs, Color_T1 (unlit) and
// CDiffuse_T1 (lit by the sun and the local lights), with the coordinates of the second and third texture passed on
// beside the first.
//
// Defines, from the client's permutation (vertex = lit + 2 * (local lights + 5 * (influences + 3 * shadow))):
//   LIT     1: the sun lights the vertex by the particles' normal
//   LIGHTS  0 to 4 local lights besides the sun (lit vertices only)
// Particles take no bone influences and receive no shadow, so every such permutation is its plain one.
// The vertices are format PNCT2: the second texture's coordinates in TEXCOORD1, the third's in the normal (the
// particles' normal is the same for every vertex of a draw and comes as the constant ParticleNormal instead).
//   RIBBON  1: a ribbon's (format PCT, unlit): its three textures read its one coordinate set

float4 Projection[4] : register(c2);
float4 TextureRows[4] : register(c6);
float4 Ambient : register(c10);
float4 SunColor : register(c11);
float4 SunDirection : register(c12);
float4 LightColor[4] : register(c17);
float4 LightPosition[4] : register(c21);
float4 Attenuation0 : register(c25);
float4 Attenuation1 : register(c26);
float4 Attenuation2 : register(c27);
float4 Emissive : register(c29);
float4 FogRow : register(c30);
float4 World[3] : register(c31);
float4 ParticleNormal : register(c241);

struct VertexIn
{
    float4 position : POSITION;
#if !RIBBON
    float3 layer2 : NORMAL;
#endif
    float4 color : COLOR0;
    float2 uv0 : TEXCOORD0;
#if !RIBBON
    float2 uv1 : TEXCOORD1;
#endif
};

struct VertexOut
{
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 t0 : TEXCOORD0;
    float2 t1 : TEXCOORD1;
    float2 t2 : TEXCOORD2;
    float fog : FOG;
};

VertexOut main(VertexIn input)
{
    VertexOut o;
    float4 view = float4(dot(World[0], input.position), dot(World[1], input.position), dot(World[2], input.position), 1.0);
    o.position = float4(dot(Projection[0], view), dot(Projection[1], view), dot(Projection[2], view), dot(Projection[3], view));
    o.fog = min(pow(max(view.z * FogRow.x + FogRow.y, 0.0), FogRow.z), 1.0);

#if LIT
    float3 normal = normalize(float3(dot(World[0].xyz, ParticleNormal.xyz), dot(World[1].xyz, ParticleNormal.xyz),
                                     dot(World[2].xyz, ParticleNormal.xyz)));
    float3 light = saturate(dot(-SunDirection.xyz, normal)) * Ambient.xyz + SunColor.xyz;
    float attenuation0[4] = { Attenuation0.x, Attenuation0.y, Attenuation0.z, Attenuation0.w };
    float attenuation1[4] = { Attenuation1.x, Attenuation1.y, Attenuation1.z, Attenuation1.w };
    float attenuation2[4] = { Attenuation2.x, Attenuation2.y, Attenuation2.z, Attenuation2.w };
    [unroll] for (int i = 0; i < LIGHTS; ++i)
    {
        float3 toLight = LightPosition[i].xyz - view.xyz;
        float squared = dot(toLight, toLight);
        float inverse = rsqrt(squared);
        float strength = 1.0 / (attenuation0[i] + attenuation1[i] * squared * inverse + attenuation2[i] * squared);
        light += LightColor[i].xyz * (strength * max(dot(toLight, normal) * inverse, 0.0));
    }
    light = saturate(light);
    o.color = saturate(input.color * float4(light, 1.0) + Emissive);
#else
    o.color = input.color;
#endif

    float3 coords0 = float3(input.uv0, 1.0);
    o.t0 = float2(dot(TextureRows[0].xyw, coords0), dot(TextureRows[1].xyw, coords0));
#if RIBBON
    o.t1 = o.t0;
    o.t2 = o.t0;
#else
    o.t1 = input.uv1;
    o.t2 = input.layer2.xy;
#endif
    return o;
}
