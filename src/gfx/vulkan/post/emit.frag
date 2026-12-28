#version 450
// Spell glow, first pass (src/mods/light_shadows.cpp): what the see-through layers (spell effects,
// fire, glows) added to the scene, a quarter of its size each way: the picture after them less a
// copy made before them, kept where it got brighter. Alpha holds that brightness times the distance
// of the solid surface behind it, so glow.frag can keep the light near where it was made.
// Metal's is emit_fragment in src/gfx/metal/nvn_metal.mm; keep the two in step.
// proj: as shadows.frag; size: the 3D picture's width and height, this image's width and height;
// scale: the 3D picture's share of the colour image (uv scale), blur direction, glow strength.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D after;
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
layout(set = 0, binding = 2) uniform sampler2D before;
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }

// As gi.frag's: not a number, below 0 and infinity taken out, so they never reach the blur.
float sane(float v) { return v >= 0.0 ? min(v, 64.0) : 0.0; }
vec3 sane(vec3 v) { return vec3(sane(v.r), sane(v.g), sane(v.b)); }

void main()
{
    vec2 uv = gl_FragCoord.xy / p.size.zw;         // over the 3D picture
    vec2 texel = p.scale.xy / p.size.xy;           // one full-size pixel, in the colour image's uv
    vec3 e = vec3(0.0);
    for (int y = 0; y < 2; y++)
    {
        for (int x = 0; x < 2; x++)
        {
            // Each bilinear read averages 2x2 pixels: four cover the 4x4 this texel stands for.
            vec2 q = uv * p.scale.xy + (vec2(x, y) * 2.0 - 1.0) * texel;
            e += max(sane(texture(after, q).rgb) - sane(texture(before, q).rgb), vec3(0.0));
        }
    }
    e *= 0.25;
    // Fog, ambient glows and other wide, faint layers lift the whole picture a little: only what
    // they add strongly (fire, lightning, a spell's core) counts as a light.
    e *= smoothstep(0.06, 0.18, dot(e, vec3(0.3, 0.59, 0.11)));
    ivec2 ip = ivec2(clamp(uv * p.size.xy, vec2(0.0), p.size.xy - 1.0));
    float z = dist(texelFetch(depthTexture, ip, 0).r);
    float lum = dot(e, vec3(0.3, 0.59, 0.11));
    result = vec4(e, lum * min(z, 500.0));
}
