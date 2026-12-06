// SPDX-License-Identifier: GPL-3.0-or-later
// Ground conform, composite pass (vs_3_0; see Engine/Source/Model2/M2GroundConform.h). Corners arrive in camera
// space and use the scene's projection constants. The camera-space position is passed through so the pixel program
// gets a point on its view ray.

float4 Projection[4] : register(c2);

struct VsOutput
{
    float4 clipPosition : POSITION;
    float3 ray : TEXCOORD0;
};

VsOutput main(float3 cameraPosition : POSITION)
{
    float4 p = float4(cameraPosition, 1.0);
    VsOutput result;
    result.clipPosition = float4(dot(Projection[0], p), dot(Projection[1], p), dot(Projection[2], p), dot(Projection[3], p));
    result.ray = cameraPosition;
    return result;
}
