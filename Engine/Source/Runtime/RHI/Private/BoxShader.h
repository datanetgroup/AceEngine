#pragma once

namespace Ace::RHI
{
    // Keep the first pipeline self-contained so tests and the launcher can run
    // from any working directory without a shader compiler on PATH.
    constexpr char BoxShader[] = R"hlsl(
        cbuffer Camera : register(b0)
        {
            float4 focus;
            float4 right;
            float4 up;
            float4 forward;
        };

        struct Pixel
        {
            float4 position : SV_Position;
            float3 color : COLOR0;
        };

        Pixel VS(float4 vertex : POSITION, float3 center : CENTER,
                 float3 size : SIZE, uint rgb : COLOR0, float yaw : YAW)
        {
            float3 local = vertex.xyz * size;
            if (yaw != 0.0)
            {
                float s, c;
                sincos(yaw, s, c);
                local.xz = float2(c * local.x + s * local.z, c * local.z - s * local.x);
            }
            float3 offset = (center - focus.xyz) + local;
            Pixel pixel;
            pixel.position = float4(dot(offset, right.xyz), dot(offset, up.xyz),
                                    0.5 + dot(offset, forward.xyz), 1.0);
            pixel.color = float3((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255)
                        * (vertex.w / 255.0);
            return pixel;
        }

        float4 PS(Pixel pixel) : SV_Target
        {
            return float4(pixel.color, 1.0);
        }
    )hlsl";
}
