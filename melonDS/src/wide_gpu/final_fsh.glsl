#version 460
// ssrecomp, GPU3D_WideGpu.h: the picture in the form GPU3D_Wide.cpp's own rasteriser leaves
// it (XRGB, the top byte the alpha: 0 where nothing was drawn), with the fog.

layout (std140, binding = 0) uniform Frame
{
    uvec4 uSize;
    vec4 uScale;
    uvec4 uFog;           // fog colour, offset, shift, flags (bit 0 fog on, bit 1 fog colours)
    uvec4 uToon[8];
    uvec4 uFogDensity[9];
};

layout (binding = 0) uniform sampler2D uColor;
layout (binding = 1) uniform usampler2D uAttr;

layout (location = 0) out vec4 oColor;

uint Density(uint i)
{
    uvec4 e = uFogDensity[i >> 2];
    uint j = i & 3u;
    return j == 0u ? e.x : j == 1u ? e.y : j == 2u ? e.z : e.w;
}

#ifdef WIDE_SCALED
uniform bool uWorldAA;

// Smooth the steps left by alpha testing after all depth and stencil tests.
// Keep the centre pixel's coverage: empty pixels mark holes for the compositor.
vec3 WorldAA(ivec2 p, vec3 center)
{
    ivec2 hi = textureSize(uColor, 0) - 1;
    if (any(lessThan(p, ivec2(1))) || any(greaterThanEqual(p, hi))) return center;
    vec4 l = texelFetch(uColor, p - ivec2(1, 0), 0);
    vec4 r = texelFetch(uColor, p + ivec2(1, 0), 0);
    vec4 u = texelFetch(uColor, p - ivec2(0, 1), 0);
    vec4 d = texelFetch(uColor, p + ivec2(0, 1), 0);
    if (min(min(l.a, r.a), min(u.a, d.a)) == 0.0) return center;

    // A stair step crosses both axes. Leave flat areas, straight edges and
    // one-pixel lines alone. Compare colour as well as brightness.
    vec3 dx = abs(l.rgb - r.rgb), dy = abs(u.rgb - d.rgb);
    float contrast = min(max(dx.r, max(dx.g, dx.b)), max(dy.r, max(dy.g, dy.b)));
    float weight = smoothstep(0.04, 0.24, contrast);
    if (weight == 0.0) return center;
    vec3 across = abs(center - l.rgb) + abs(center - r.rgb);
    vec3 along = abs(center - u.rgb) + abs(center - d.rgb);
    if (length(across - dx) + length(along - dy) > 0.25) return center;
    return mix(center, (l.rgb + r.rgb + u.rgb + d.rgb) * 0.25, 0.6 * weight);
}
#endif

void main()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 c = texelFetch(uColor, p, 0);
    uint stored = uint(c.a * 255.0 + 0.5);
    if (stored == 0u)
    {
        // A pixel left out between two polygons that meet (the graphics chip's rules for which
        // pixels an edge covers are not the DS's: dotted black lines along the seams of
        // SoulSilver's ground): the pixel beside it, when there is something drawn on both sides
        // of it, across or up and down. (Nothing drawn on one side is the end of the world.)
        ivec2 last = ivec2(uSize.xy) - 1;
        ivec2 l = clamp(p - ivec2(1, 0), ivec2(0), last), r = clamp(p + ivec2(1, 0), ivec2(0), last);
        ivec2 u = clamp(p - ivec2(0, 1), ivec2(0), last), d = clamp(p + ivec2(0, 1), ivec2(0), last);
        vec4 cl = texelFetch(uColor, l, 0), cr = texelFetch(uColor, r, 0);
        vec4 cu = texelFetch(uColor, u, 0), cd = texelFetch(uColor, d, 0);
        if (l != p && r != p && cl.a > 0.0 && cr.a > 0.0)
        {
            p = l;
            c = cl;
        }
        else if (u != p && d != p && cu.a > 0.0 && cd.a > 0.0)
        {
            p = u;
            c = cu;
        }
        else
        {
            oColor = vec4(0.0);
            return;
        }
        stored = uint(c.a * 255.0 + 0.5);
    }
#ifdef WIDE_SCALED
    if (uWorldAA) c.rgb = WorldAA(p, c.rgb);
#endif
    uvec3 rgb = uvec3(c.rgb * 255.0 + 0.5);
    // (alpha + 1) / 32 back to alpha, and to 8 bits.
    uint a = uint(float(stored) * 32.0 / 255.0 + 0.5) - 1u;
    uint a8 = (a << 3) | (a >> 2);

    uvec2 attr = texelFetch(uAttr, p, 0).xy;
    if ((uFog.w & 3u) == 3u && attr.y != 0u)
    {
        uint z = attr.x, id, frac;
        if (z < uFog.y)
        {
            id = 0u;
            frac = 0u;
        }
        else
        {
            z -= uFog.y;
            z = (z >> 2) << uFog.z;
            id = z >> 17;
            if (id >= 32u)
            {
                id = 32u;
                frac = 0u;
            }
            else
                frac = z & 0x1FFFFu;
        }
        uint density = (Density(id) * (0x20000u - frac) + Density(id + 1u) * frac) >> 17;
        if (density >= 127u) density = 128u;
        if (density != 0u)
        {
            uint fc = uFog.x;
            uvec3 fog = uvec3((fc << 3) & 0xF8u, (fc >> 2) & 0xF8u, (fc >> 7) & 0xF8u);
            rgb = (fog * density + rgb * (128u - density)) >> 7;
        }
    }
#ifdef WIDE_SWAP_RB
    // (Read back as RGBA where BGRA cannot be asked for: OpenGL ES.)
    oColor = vec4(vec3(rgb.bgr) / 255.0, float(a8) / 255.0);
#else
    oColor = vec4(vec3(rgb) / 255.0, float(a8) / 255.0);
#endif
}
