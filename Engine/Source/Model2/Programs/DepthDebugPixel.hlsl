// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade spike (Engine/Source/Model2/M2DepthFade.h): a blended model batch drawn as the scene's depth behind
// it, coloured by its distance, to see that the Vulkan device gives a program the scene's depth on sampler 13.

#define NEAR 15.0
#define MID 40.0

// x / (raw - y) the distance of a depth-buffer value; zw one over the scene's size (M2DepthFadeRule::DepthRow).
float4 DepthRow : register(c30);
sampler2D SceneDepth : register(s13);

float4 main(float2 pixel : VPOS) : COLOR0
{
    float raw = tex2Dlod(SceneDepth, float4((pixel + 0.5) * DepthRow.zw, 0, 0)).x;
    float distance = DepthRow.x / (raw - DepthRow.y);
    // One channel a range, so stacked layers keep it: red nearer than NEAR yards, green to MID, blue beyond, white for
    // nothing drawn there.
    if (raw > 0.9999)
        return float4(1.0, 1.0, 1.0, 1.0);
    return float4(distance < NEAR ? 1.0 : 0.0, distance >= NEAR && distance < MID ? 1.0 : 0.0, distance >= MID ? 1.0 : 0.0, 1.0);
}
