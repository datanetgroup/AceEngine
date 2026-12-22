#pragma once

namespace Ace::RHI
{
    constexpr auto MeshShader = R"hlsl(
        cbuffer View : register(b0)
        {
            float4 clipX, clipY, clipZ, clipW;
            float4 lightX, lightY, lightZ;
            float4 sun;
        };
        Texture2D<float4> albedo : register(t0);
        cbuffer Surface : register(b1)
        {
            float4 eye;
            float metallic, roughness, opacity;
            uint emission;
        };
        Texture2D<float> shadow : register(t1);
        Texture2D<float> selection : register(t2);
        SamplerState tile : register(s0);

        struct Input
        {
            float3 position : POSITION;
            float3 normal : NORMAL;
            float2 uv : TEXCOORD;
            float4 rowX : MODEL0;
            float4 rowY : MODEL1;
            float4 rowZ : MODEL2;
            uint rgb : COLOR;
            uint flags : FLAGS;
            float2 scale : SCALE;
        };

        float3 RGB(uint value)
        {
            return float3((value >> 16) & 255, (value >> 8) & 255, value & 255) / 255.0;
        }

        float4 World(Input vertex)
        {
            float4 local = float4(vertex.position, 1);
            return float4(dot(vertex.rowX, local), dot(vertex.rowY, local), dot(vertex.rowZ, local), 1);
        }

        float4 Camera(float4 p)
        {
            return float4(dot(clipX,p), dot(clipY,p), dot(clipZ,p), dot(clipW,p));
        }

        float3 LightSpace(float4 p)
        {
            return float3(dot(lightX,p), dot(lightY,p), dot(lightZ,p));
        }

        struct Caster
        {
            float4 pos : SV_Position;
            float2 uv : TEXCOORD;
            nointerpolation uint flags : FLAGS;
        };

        Caster VSDepth(Input vertex)
        {
            Caster output;
            output.pos = float4(LightSpace(World(vertex)), 1);
            output.uv = vertex.uv * vertex.scale;
            output.flags = vertex.flags;
            return output;
        }

        void PSDepth(Caster input)
        {
            const uint cutoff = input.flags >> 8;
            if (cutoff)
                clip(albedo.SampleLevel(tile, input.uv, 0).a * 255 - cutoff);
        }

        struct Pixel
        {
            float4 pos : SV_Position;
            float3 normal : NORMAL;
            float2 uv : TEXCOORD;
            float3 light : TEXCOORD1;
            float3 world : TEXCOORD2;
            float3 color : COLOR;
            nointerpolation uint flags : FLAGS;
        };

        Pixel VSMesh(Input vertex)
        {
            Pixel output;
            float4 world = World(vertex);
            output.pos = Camera(world);
            float3 a = vertex.rowX.xyz, b = vertex.rowY.xyz, c = vertex.rowZ.xyz;
            // Inverse transpose, including reflected and nonuniform scales.
            float3 u = cross(b,c), v = cross(c,a), w = cross(a,b);
            output.normal = normalize(float3(dot(u,vertex.normal), dot(v,vertex.normal), dot(w,vertex.normal)))
                            * sign(dot(a,u));
            output.uv = vertex.uv * vertex.scale;
            output.light = LightSpace(world);
            output.world = world.xyz;
            output.color = RGB(vertex.rgb);
            output.flags = vertex.flags;
            return output;
        }

        float Visibility(float3 p, float3 normal, float cosine)
        {
            if (sun.w <= 0 || cosine <= 0 || any(abs(p.xy) > .997) || p.z <= 0 || p.z >= 1)
                return 1;
            // Each filter tap sees a different point on a sloped receiver.
            // Compare against the depth of its plane at the texel center.
            float2 uv = (float2(p.x, -p.y) * .5 + .5) * 1024;
            float2 slope = float2(dot(normal,normalize(lightX.xyz)), -dot(normal,normalize(lightY.xyz)))
                         / (1024 * max(.04, cosine));
            float count = 0;
            [unroll] for (int y = -1; y <= 1; ++y)
                [unroll] for (int x = -1; x <= 1; ++x)
                {
                    int2 tap = int2(uv) + int2(x,y);
                    float depth = p.z + dot(slope, (float2(tap) + .5) - uv) - .00012;
                    count += depth <= shadow.Load(int3(tap, 0)) ? 1 : 0;
                }
            return count / 9;
        }

        struct Output { float4 color : SV_Target0; float selected : SV_Target1; };
        Output PSMesh(Pixel input)
        {
            Output output;
            float4 pixel = albedo.Sample(tile, input.uv);
            clip(pixel.a * 255 - (input.flags >> 8));
            float3 material = input.color * pixel.rgb;
            float3 normal = normalize(input.normal);
            float n = saturate(dot(normal, sun.xyz));
            float sky = .5 + .5 * normal.y;
            float3 ambient = lerp(float3(.29,.32,.38), float3(.51,.57,.63), sky);
            float3 light = ambient + (abs(sun.w) * n * Visibility(input.light,normal,n)) * float3(1,.93,.8);
            float3 shaded = (input.flags & 2) ? material : material * light;
            output.color = float4((input.flags & 4) ? .5 * normal + .5 : shaded, 1);
            output.selected = (input.flags & 1) ? 1 : 0;
            return output;
        }

        float3 DecodeRgb(float3 rgb)
        {
            return lerp(rgb / 12.92, pow((rgb + .055) / 1.055, 2.4), step(.04045, rgb));
        }

        float3 EncodeRgb(float3 radiance)
        {
            float3 x = saturate(radiance);
            return lerp(x * 12.92, 1.055 * pow(x, 1.0/2.4) - .055, step(.0031308, x));
        }

        // GGX normal distribution with Smith masking and Schlick Fresnel.
        // Lighting and emission use linear color. The display target is UNORM.
        float3 SurfaceLighting(Pixel input, float3 rgb, float3 n)
        {
            float3 toEye = eye.xyz - input.world * eye.w;
            float3 v = toEye * rsqrt(max(dot(toEye, toEye), 1e-8));
            if (dot(n, v) < 0)
                n = -n;
            float3 l = sun.xyz;
            float3 h = (l + v) * rsqrt(max(dot(l + v, l + v), 1e-8));
            float nl = saturate(dot(n, l));
            float nv = max(.001, saturate(dot(n, v)));
            float nh = saturate(dot(n, h));
            float vh = saturate(dot(v, h));
            float r = max(.08, roughness);
            float a2 = r*r*r*r;
            float d = nh*nh*(a2 - 1) + 1;
            float distribution = a2 / (3.14159265 * d * d);
            float k = (r + 1)*(r + 1) * .125;
            float visibility = .25 / ((nl*(1-k)+k) * (nv*(1-k)+k));
            float3 base = DecodeRgb(input.color) * DecodeRgb(rgb);
            float3 f0 = lerp(.04, base, metallic);
            float3 f = f0 + (1 - f0) * pow(1 - vh, 5);
            float3 diffuse = (1 - f) * (1 - metallic) * base / 3.14159265;
            float3 specular = distribution * visibility * f;
            float3 direct = (diffuse + specular) * nl * abs(sun.w) * 3.14159265 *
                Visibility(input.light, n, nl) * float3(1,.93,.8);
            float3 sky = lerp(float3(.055,.065,.09), float3(.19,.235,.32), n.y*.5 + .5);
            float3 indirect = sky * (base * (1 - metallic) + f0 * (1 - .5*r));
            return EncodeRgb(direct + indirect + DecodeRgb(RGB(emission)));
        }

        Output ShadeSurface(Pixel input, bool masked, bool translucent)
        {
            float4 texel = albedo.Sample(tile, input.uv);
            if (masked)
                clip(texel.a * 255 - (input.flags >> 8));
            float alpha = translucent ? texel.a * opacity : 1;
            if (translucent)
                clip(alpha * 255 - 1);
            float3 n = normalize(input.normal);
            float3 shaded = (input.flags & 2) ? texel.rgb * input.color : SurfaceLighting(input, texel.rgb, n);
            Output output;
            output.color = float4((input.flags & 4) ? .5 * n + .5 : shaded, alpha);
            output.selected = (input.flags & 1) ? 1 : 0;
            return output;
        }
        Output PSOpaque(Pixel input) { return ShadeSurface(input, false, false); }
        Output PSMasked(Pixel input) { return ShadeSurface(input, true, false); }
        Output PSTranslucent(Pixel input) { return ShadeSurface(input, false, true); }

        struct Guide { float4 position : SV_Position; float3 color : COLOR; };
        Guide VSGuide(float3 position : POSITION, uint color : COLOR)
        {
            Guide result;
            result.position = Camera(float4(position,1));
            result.color = RGB(color);
            return result;
        }
        float4 PSGuide(Guide input) : SV_Target { return float4(input.color, 1); }

        float4 VSOutline(uint id : SV_VertexID) : SV_Position
        {
            return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
        }
        float4 PSOutline(float4 position : SV_Position) : SV_Target
        {
            int2 p = int2(position.xy);
            if (selection.Load(int3(p, 0)) > .5)
                discard;
            float edge = 0;
            [unroll] for (int i = -2; i <= 2; ++i)
            {
                edge += selection.Load(int3(p + int2(i,0), 0));
                edge += selection.Load(int3(p + int2(0,i), 0));
            }
            if (edge < .5)
                discard;
            return float4(1,.72,.19,1);
        }
    )hlsl";
}
