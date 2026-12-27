/// The app's only shader, as source: iOS compiles it at launch. As a .metal file it would need Apple's separate Metal
/// Toolchain download (840 MB) on every build machine, which does not always install.
let shaderSource = """
#include <metal_stdlib>
using namespace metal;

struct Uniforms { float4 window; float2 texels; float flash; float pixelsPerCell; };
struct V { float4 pos [[position]]; float2 uv; };

vertex V quadVertex(uint i [[vertex_id]], constant Uniforms &u [[buffer(0)]]) {
    float2 p = float2(i & 1, i >> 1);
    return { float4(p.x * 2 - 1, 1 - p.y * 2, 0, 1), u.window.xy + p * u.window.zw };
}

fragment float4 quadFragment(V in [[stage_in]], constant Uniforms &u [[buffer(0)]],
                             texture2d<float> cells [[texture(0)]], texture2d<float> glow [[texture(1)]]) {
    constexpr sampler smooth(filter::linear, address::clamp_to_edge);
    // crisp cells with a one-pixel soft edge, so a non-integer scale does not shimmer
    float2 p = in.uv * u.texels - 0.5, base = floor(p), f = p - base;
    f = clamp((f - 0.5) * u.pixelsPerCell + 0.5, 0.0, 1.0);
    float2 uv = (base + 0.5 + f) / u.texels;
    float3 c = cells.sample(smooth, uv).rgb + glow.sample(smooth, in.uv).rgb;
    return float4(c + u.flash * float3(1.0, 0.93, 0.8), 1);
}
"""
