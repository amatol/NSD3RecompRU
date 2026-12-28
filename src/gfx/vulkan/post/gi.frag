#version 450
// Bounce light (src/mods/light_shadows.cpp, setting ssgi), first pass, half size: light the solid
// world round each point gives it. For each pixel, 16 points of the picture on a spiral round it
// (within about 12 world units) are taken as small lit surfaces: each one's colour (the scene as
// drawn so far, from a copy) is gathered, weighted by how squarely it faces this point's surface (its
// normal from the neighbouring depths) and by distance. So a lit red carpet tints the wall beside
// it and a bright floor lifts what stands on it. glow, alpha: this pixel's distance, for the blur.
// Metal's is gi_fragment in src/gfx/metal/nvn_metal.mm; keep the two in step.
// proj: as shadows.frag; size: the 3D picture's width and height, this image's; scale: 1 when
// `drawn` holds last frame's picture, unused, blur direction, strength.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
// What is drawn with the see-through layers (the rift obelisk) is already in the depth but not yet in
// the scene, where the lit ground behind it still shows, and would give off that ground's light.
// drawn: last frame's picture with those layers, half size (gidrawn.frag); where it is much darker
// than the scene, its colour is the one taken.
layout(set = 0, binding = 2) uniform sampler2D drawn;
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }
float depthat(vec2 px)
{
    return texelFetch(depthTexture, ivec2(clamp(px, vec2(0.0), p.size.xy - 1.0)), 0).r;
}
vec3 viewpos(vec2 px, float d)
{
    vec2 uv = px / p.size.xy;
    float t = dist(d);
    return vec3((uv.x * 2.0 - 1.0) * t / p.proj.x, (1.0 - uv.y * 2.0) * t / p.proj.y, t);
}
// A colour that can be gathered: not a number, below 0 and infinity (which an HDR scene can hold)
// are taken out, or one such pixel would spread over the screen from frame to frame (issue #620).
float sane(float v) { return v >= 0.0 ? min(v, 64.0) : 0.0; }
vec3 sane(vec3 v) { return vec3(sane(v.r), sane(v.g), sane(v.b)); }
vec3 gicolor(vec2 px)
{
    vec3 s = sane(texelFetch(scene, ivec2(px), 0).rgb);
    if (p.scale.x < 0.5) return s;
    vec3 f = sane(texelFetch(drawn, ivec2(px) / 2, 0).rgb);
    const vec3 luma = vec3(0.299, 0.587, 0.114);
    return mix(f, s, smoothstep(0.4, 0.7, dot(f, luma) / max(dot(s, luma), 1e-4)));
}
float noise(vec2 q) { return fract(52.9829189 * fract(dot(q, vec2(0.06711056, 0.00583715)))); }

void main()
{
    // The full-size pixel this half-size one stands for (its top left one, on a texel centre).
    vec2 px = floor(gl_FragCoord.xy) * 2.0 + 0.5;
    float d = depthat(px);
    if (d >= 0.99999) { result = vec4(0.0, 0.0, 0.0, 1e4); return; }
    vec3 c = viewpos(px, d);
    vec3 r = viewpos(px + vec2(1, 0), depthat(px + vec2(1, 0)));
    vec3 l = viewpos(px - vec2(1, 0), depthat(px - vec2(1, 0)));
    vec3 u = viewpos(px - vec2(0, 1), depthat(px - vec2(0, 1)));
    vec3 dn = viewpos(px + vec2(0, 1), depthat(px + vec2(0, 1)));
    vec3 dx = abs(r.z - c.z) < abs(c.z - l.z) ? r - c : c - l;
    vec3 dy = abs(dn.z - c.z) < abs(c.z - u.z) ? dn - c : c - u;
    vec3 n = normalize(cross(dx, dy));
    if (dot(n, -c) < 0.0) n = -n;
    const float R = 12.0;
    float rpx = clamp(R * p.proj.x * 0.5 * p.size.x / c.z, 8.0, 160.0);
    float a0 = noise(gl_FragCoord.xy) * 6.2831853;
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < 16; i++)
    {
        float ang = a0 + float(i) * 2.3999632;
        float rad = sqrt((float(i) + 0.5) / 16.0) * rpx;
        vec2 sp = px + vec2(cos(ang), sin(ang)) * rad;
        if (any(lessThan(sp, vec2(0.0))) || any(greaterThanEqual(sp, p.size.xy))) continue;
        float sd = depthat(sp);
        total += 1.0;
        if (sd >= 0.99999) continue;
        vec3 w = viewpos(sp, sd) - c;
        float len = length(w);
        if (len < 0.3) continue;
        // Facing this surface, and near: a point behind it or far off gives nothing.
        float facing = max(0.0, dot(n, w / len) - 0.1);
        float fall = clamp(1.0 - len / R, 0.0, 1.0);
        if (facing * fall > 0.0) sum += gicolor(sp) * (facing * fall);
    }
    result = vec4(total > 0.0 ? sum * (2.0 / total) : vec3(0.0), c.z);
}
