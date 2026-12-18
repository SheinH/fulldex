// emu3ds: omega-nx's battle program (zakuro_gpu BATTLE_SOURCE), GLSL 3.30, the bottom screen read upright
#pragma once
static const char* kBattleShader = R"GLSL(#version 330 core
precision highp float;
precision highp int;
uniform highp sampler2D source;
uniform ivec4 area;
uniform ivec4 screen;
uniform float p[80];
// the panel's pixels to the layout's, which the numbers are in
uniform float scale;
layout(location = 0) out vec4 color;
// emu3ds: the bottom screen in the core's frame, upright: its top left texel at (origin.x, origin.y - 1)
uniform ivec2 origin;
ivec2 to_texture(ivec2 s) {
    return ivec2(origin.x + s.x, origin.y - 1 - s.y);
}
vec3 fetch(ivec2 s) {
    return texelFetch(source, to_texture(clamp(s, ivec2(0), screen.xy - 1)), 0).rgb;
}
// the bottom screen at a point of it, in its own 320x240 pixels
vec3 bt(vec2 g) {
    // omega-nx: per pixel, as the Switch's compiler read a point from the
    // uniforms alone wrong
    g *= 1.0 + 0.0 * gl_FragCoord.x;
    vec2 at = g * vec2(screen.xy) / vec2(320.0, 240.0) - 0.5;
    vec2 b = floor(at);
    vec2 f = at - b;
    ivec2 i = ivec2(b);
    return mix(mix(fetch(i), fetch(i + ivec2(1, 0)), f.x), mix(fetch(i + ivec2(0, 1)), fetch(i + ivec2(1, 1)), f.x), f.y);
}
// omega-nx: macros, so every read of p is at a fixed index: on the Switch
// (uam) a read at an index passed into a function came back wrong (the move
// panels grey and their words missing, 2026-11-20)
#define pp(i) vec2(p[i], p[(i) + 1])
// (15: 0 brightness, 1 the dimmest channel, 2 how red: Ultra Sun and Moon's red arrow on a move)
float pv(vec2 g) { vec3 c = bt(g); return p[15] > 1.5 ? c.r - max(c.g, c.b) : p[15] > 0.5 ? min(c.r, min(c.g, c.b)) : dot(c, vec3(0.299, 0.587, 0.114)); }
bool blu(vec2 g) { vec3 c = bt(g); return c.b > 0.7 && c.r < 0.55 && c.b > c.g; }
float sel() {
    if (p[14] < 0.5) return 0.0;
    if (p[57] > 0.5 && blu(pp(53)) && blu(pp(55))) return 0.0;
    float m = max(max(pv(pp(16)), pv(pp(18))), max(pv(pp(20)), pv(pp(22))));
    return p[15] > 1.5 ? smoothstep(0.35, 0.55, m) : p[15] > 0.5 ? smoothstep(0.6, 0.75, m) : smoothstep(0.55, 0.75, m);
}
float gsel() {
    if (p[66] < 0.5) return 0.0;
    float m = 0.0;
    // omega-nx: the points copied out first: on the Switch (uam) the numbers
    // read at an index worked out in a loop came back wrong, and the reads of
    // them elsewhere with them (every battle button the POKEMON button's
    // green, Discord, 0133)
    vec2 at[4] = vec2[4](pp(58), pp(60), pp(62), pp(64));
    for (int i = 0; i < 4; i++) {
        vec3 c = bt(at[i]);
        m = max(m, smoothstep(0.05, 0.12, c.g - max(c.r, c.b)) * smoothstep(0.55, 0.7, c.g));
    }
    return m;
}
float shape_d(vec2 q) {
    vec2 b = vec2(p[4], p[5]);
    int shape = int(p[1]);
    float radius = p[6], slant = p[7];
    // Ultra Sun and Moon (CharizardMT's look): 3 a box with its corners cut by radius; 4 a move bar, a box with its
    // lower left cut from (0, p[77]) to (slant, its height)
    if (shape == 5) {
        // a move's details panel: a box between a wavy top (37..45) and bottom (46..54), at nine points across
        vec2 a = abs(q - b * 0.5) - b * 0.5;
        float bx = length(max(a, 0.0)) + min(max(a.x, a.y), 0.0);
        float fx = clamp(q.x / b.x * 8.0, 0.0, 7.999);
        int i = int(floor(fx));
        float f = fx - float(i);
        float t0 = p[37], t1 = p[38], b0 = p[46], b1 = p[47];
        if (i == 1) { t0 = p[38]; t1 = p[39]; b0 = p[47]; b1 = p[48]; }
        if (i == 2) { t0 = p[39]; t1 = p[40]; b0 = p[48]; b1 = p[49]; }
        if (i == 3) { t0 = p[40]; t1 = p[41]; b0 = p[49]; b1 = p[50]; }
        if (i == 4) { t0 = p[41]; t1 = p[42]; b0 = p[50]; b1 = p[51]; }
        if (i == 5) { t0 = p[42]; t1 = p[43]; b0 = p[51]; b1 = p[52]; }
        if (i == 6) { t0 = p[43]; t1 = p[44]; b0 = p[52]; b1 = p[53]; }
        if (i == 7) { t0 = p[44]; t1 = p[45]; b0 = p[53]; b1 = p[54]; }
        return max(bx, max(mix(t0, t1, f) - q.y, q.y - mix(b0, b1, f)));
    }
    if (shape == 3 || shape == 4) {
        vec2 a = abs(q - b * 0.5) - b * 0.5;
        float bx = length(max(a, 0.0)) + min(max(a.x, a.y), 0.0);
        if (shape == 3) return max(bx, (a.x + a.y + radius) * 0.70710678);
        vec2 e = vec2(slant, b.y - p[77]);
        return max(bx, dot(q - vec2(0.0, p[77]), normalize(vec2(-e.y, e.x))));
    }
    if (shape == 0) {
        vec2 r = abs(q - b * 0.5) - b * 0.5 + radius;
        return length(max(r, 0.0)) + min(max(r.x, r.y), 0.0) - radius;
    }
    if (shape == 2) {
        float hh = b.y * 0.5, pw = slant;
        vec2 r = vec2(min(q.x, b.x - q.x), abs(q.y - hh));
        return max((pw * r.y - hh * r.x) / sqrt(pw * pw + hh * hh), r.y - hh);
    }
    float h = b.y, w = b.x, len = sqrt(h * h + slant * slant);
    float dl = dot(q - vec2(0.0, h), vec2(-h, -slant)) / len;
    float dr = dot(q - vec2(w, h), vec2(h, -slant)) / len;
    return max(max(-q.y, q.y - h), max(dl, dr));
}
// usumfix's px_is: 1 BAG's yellow, 2 the quick ball's orange, 3 bright, 4 the weather tab's blue, 5 RUN's cyan,
// 6 the info buttons' orange, 7 a Pokemon's light blue disc (or a move's "i")
bool isc(vec3 c, float k) {
    vec3 C = c * 255.0;
    if (k < 1.5) return C.r > 220.0 && C.g > 120.0 && C.g < 235.0 && C.b < 100.0;
    if (k < 2.5) return C.r > 230.0 && C.g > 120.0 && C.g < 190.0 && C.b < 90.0;
    if (k < 3.5) return C.r + C.g + C.b > 450.0;
    if (k < 4.5) return C.b > 150.0 && C.r < 60.0 && C.g < 150.0;
    if (k < 5.5) return C.g > 170.0 && C.b > 200.0 && C.r < 120.0;
    if (k < 6.5) return C.r > 220.0 && C.g > 60.0 && C.g < 160.0 && C.b < 100.0;
    return c.b > 0.85 && c.b > c.r + 0.12;
}
#define inside(q, i) ((q).x > p[i] && (q).y > p[(i) + 1] && (q).x < p[(i) + 2] && (q).y < p[(i) + 3])
float PC24(int c) { return c == 0 ? p[24] : c == 1 ? p[25] : c == 2 ? p[26] : c == 3 ? p[27] : p[28]; }
void main() {
    // this pixel of the piece, from its top left
    vec2 v = vec2(gl_FragCoord.x - float(area.x), float(area.y + area.w) - gl_FragCoord.y) / scale;
    int mode = int(p[0]);
    // a target plate's pieces: only where the game draws that plate (its
    // dark top band and dark lower edge), so an empty place shows nothing
    // (1); a button the game draws blue, two points of it blue and, if
    // given, a third not (2: SHIFT, the turn buttons); the Mega Evolution
    // button, its ring's green, purple and yellow (3); the menus (4, 5)
    int present = int(p[67] + 0.5);
    if (present == 1) {
        vec3 band = bt(pp(68)), edge = bt(pp(70));
        if (max(band.r, max(band.g, band.b)) > 0.59 || max(edge.r, max(edge.g, edge.b)) > 0.24) discard;
    } else if (present == 2) {
        if (!blu(pp(68)) || !blu(pp(70)) || (p[72] > 0.5 && blu(pp(73)))) discard;
    } else if (present == 3) {
        vec3 g = bt(pp(68)), u = bt(pp(70)), y = bt(pp(73));
        bool green = g.g > 0.59 && g.g > g.r + 0.16 && g.g > g.b + 0.16;
        bool purple = u.b > 0.59 && u.r > u.g + 0.16 && u.b > u.g + 0.24;
        bool yellow = y.r > 0.67 && y.g > 0.47 && y.b + 0.16 < y.g;
        if (!(green && purple && yellow)) discard;
    } else if (present == 6) {
        // Ultra Sun and Moon: orange at both points (the quick ball's Y badge, a Pokemon's info bubble)
        vec3 a = bt(pp(68)), b = bt(pp(70));
        bool oa = a.r > 0.8 && a.g > 0.35 && a.g < 0.75 && a.b < 0.45;
        bool ob = b.r > 0.8 && b.g > 0.35 && b.g < 0.75 && b.b < 0.45;
        if (!(oa && ob)) discard;
    } else if (present == 8) {
        // Ultra Sun and Moon: Z-Power's gold column, yellow at both points
        vec3 a = bt(pp(68)), b = bt(pp(70));
        if (!(a.r > 0.75 && a.g > 0.55 && a.b < 0.5 && b.r > 0.75 && b.g > 0.55 && b.b < 0.5)) discard;
    } else if (present == 7) {
        // Ultra Sun and Moon: a Pokemon on the field, its light blue disc at both points
        vec3 a = bt(pp(68)), b = bt(pp(70));
        if (!(a.b > 0.85 && a.b > a.r + 0.12 && b.b > 0.85 && b.b > b.r + 0.12)) discard;
    } else if (present == 10) {
        // usumfix's mask_ok: the game's lettering lighter than its plate (68..71 the plate, 72..75 the letters)
        vec3 L = vec3(0.299, 0.587, 0.114);
        float pl = (dot(bt(pp(68)), L) + dot(bt(pp(70)), L)) * 0.5, fl = (dot(bt(pp(72)), L) + dot(bt(pp(74)), L)) * 0.5;
        if (fl - pl <= 0.2) discard;
    } else if (present == 12 || present == 13) {
        // the big button of the move list there (12) or not (13): Z-Power's lettering (68..71: a point of its plate,
        // one of its letters) or Mega Evolution's (72..75) lighter than its plate
        vec3 L = vec3(0.299, 0.587, 0.114);
        bool z = dot(bt(pp(70)), L) - dot(bt(pp(68)), L) > 0.2, m = dot(bt(pp(74)), L) - dot(bt(pp(72)), L) > 0.2;
        if ((z || m) != (present == 12)) discard;
    } else if (present == 11) {
        // usumfix's colour tests: a point (68, 69) of a kind (70) or not (71), and another (72..75)
        bool ta = isc(bt(pp(68)), p[70]) != (p[71] > 0.5), tb = isc(bt(pp(72)), p[74]) != (p[75] > 0.5);
        if (!(ta && tb)) discard;
    } else if (present == 4 || present == 5) {
        // the command menu while its FIGHT burst is red at three of four
        // points (4), the move list while three of four of its panels'
        // edges are dark (5): not while the game shows them blurred and
        // dimmed, waiting on the other side (orasfix's shows_menu)
        int n = 0;
        vec2 at[4] = vec2[4](pp(68), pp(70), pp(72), pp(74));
        for (int i = 0; i < 4; i++) {
            vec3 c = bt(at[i]);
            if (present == 4 ? (c.r > 0.745 && c.g < 0.353 && c.b < 0.314) : max(c.r, max(c.g, c.b)) < 0.235) n++;
        }
        if (n < 3) discard;
    }
    vec2 q = v - vec2(p[2], p[3]);
    vec2 box = vec2(p[4], p[5]);
    if (mode == 4) {
        // a piece of the game's art, soft at its edges
        vec2 l = q / box;
        vec3 t = bt(mix(pp(24), pp(26), l));
        vec2 e = min(q, box - q);
        float a = smoothstep(0.0, p[8], min(e.x, e.y));
        if (p[36] > 3.5) {
            // Ultra Sun and Moon: FIGHT's lettering on its burst: the burst's bright colours keyed out, the white
            // letters and their dark edges kept
            float mx = max(t.r, max(t.g, t.b)), mn = min(t.r, min(t.g, t.b));
            if (mx > 0.5 && mx - mn > 0.35) a = 0.0;
        } else if (p[36] > 2.5) {
            // Ultra Sun and Moon: a symbol on its button's gold (Z-Power's), the gold keyed out
            // (only its bright yellow rays: the symbol's own darker gold stays)
            if (t.r > 0.85 && t.g > 0.62 && t.b < 0.55 && t.r - t.b > 0.40) a = 0.0;
            // (and nothing outside its outline: the hat's triangle over the zigzag; the button's edge stays out)
            vec2 s = q / box;
            bool hat = s.y < 0.56 && abs(s.x - 0.5) < 0.52 * clamp(s.y / 0.45, 0.0, 1.0) + 0.02;
            bool zig = s.y > 0.40 && abs(s.x - 0.5) < 0.31;
            if (!hat && !zig) a = 0.0;
        } else if (p[36] > 1.5) {
            // Ultra Sun and Moon's icons on the arena: its pale tinted ground and the light blue disc under them keyed out
            float mx = max(t.r, max(t.g, t.b)), mn = min(t.r, min(t.g, t.b));
            bool ground = t.g >= t.r && t.g >= t.b - 0.02 && mn > 0.70 && mx - mn < 0.28 && mx - mn > 0.045;
            bool disc = t.b > 0.85 && t.b > t.r + 0.12 && t.r > 0.55;
            if (ground || disc) a = 0.0;
            // (usumfix cuts the icon out from its dark outline in: a light pixel stays only with dark on all four
            // sides of it within 24, so the arena's white rings go and the icon's own white stays)
            if (a > 0.0 && mn > 0.62) {
                vec2 ga = mix(pp(24), pp(26), l);
                vec2 dirs[4] = vec2[4](vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0));
                for (int k = 0; k < 4; k++) {
                    bool hit = false;
                    for (int s = 1; s <= 24; s++) {
                        vec3 c = bt(ga + dirs[k] * float(s));
                        if (max(c.r, max(c.g, c.b)) < 0.50) { hit = true; break; }
                    }
                    if (!hit) { a = 0.0; break; }
                }
            }
        } else if (p[36] > 0.5) a *= smoothstep(0.45, 0.72, dot(t, vec3(0.299, 0.587, 0.114)));
        if (inside(q, 37) || inside(q, 41)) a = 0.0;
        if (inside(q, 45)) {
            float mx = max(t.r, max(t.g, t.b)), mn = min(t.r, min(t.g, t.b));
            float sat = mx < 0.02 ? 0.0 : (mx - mn) / mx;
            float g = 1.0 - smoothstep(0.22, 0.34, sat);
            float dk = 1.0 - smoothstep(0.28, 0.4, mx);
            t = mix(t, vec3(0.03, 0.15, 0.23), g * dk);
            a *= 1.0 - g * (1.0 - dk);
        }
        if (inside(q, 49)) a *= 1.0 - smoothstep(0.55, 0.7, min(t.r, min(t.g, t.b)));
        if (a <= 0.0) discard;
        color = vec4(t, a);
        return;
    }
    // (78: grown by this round its outline, as usumfix's pieces are)
    float d = shape_d(q) - p[78];
    if (mode == 1) {
        // (28: usumfix's shadow, full inside, falling off outside)
        float a = p[28] > 0.5 ? (d > 0.0 ? pow(1.0 - smoothstep(0.0, p[8], d), 2.0) : 1.0) : 1.0 - smoothstep(-p[8], p[8], d);
        color = vec4(p[24], p[25], p[26], p[27] * a);
        return;
    }
    float s = max(sel(), p[13]), gv = gsel();
    vec3 gold = p[76] > 0.5 ? vec3(1.0, 0.84, 0.32) : vec3(1.0, 0.82, 0.25), green = vec3(0.68, 0.96, 0.44);
    float glow = max(s, gv * 0.95);
    vec3 gc = p[76] > 1.5 ? vec3(0.86, 0.25, 1.0) : mix(green, gold, clamp(s * 3.0, 0.0, 1.0));
    if (d > 0.0) {
        float a = glow * 0.9 * (1.0 - smoothstep(0.0, p[8], d));
        if (a <= 0.0) discard;
        color = vec4(gc, a);
        return;
    }
    vec2 l = vec2(clamp((q.x - p[11]) / (box.x - p[11] - p[12]), 0.0, 1.0), q.y / box.y);
    vec3 body;
    vec3 line = vec3(-1.0);
    if (mode == 8) {
        // the game's surface, row for row with its word
        float gy = clamp(p[28] + (q.y - p[29]) / p[30], p[26], p[27]);
        body = (bt(vec2(p[24], gy)) + bt(vec2(mix(p[24], p[25], 0.5), gy)) + bt(vec2(p[25], gy))) / 3.0;
    } else if (mode == 13) {
        // the commanded Pokemon's icon: of those on the burst, the one not faded into its red
        float best = -1.0;
        float bc = p[24];
        float xs[5] = float[5](p[24], p[25], p[26], p[27], p[28]);
        for (int c = 0; c < 5; c++) {
            float t = 0.0;
            for (int j = 0; j < 5; j++) {
                for (int i = 0; i < 5; i++) {
                    vec3 k = bt(vec2(xs[c] - 14.0 + float(i) * 7.0, 121.0 + float(j) * 6.0));
                    t += max(0.0, k.b - 0.25) + max(0.0, k.g - 0.65) + max(0.0, 0.55 - k.r) + (max(k.r, max(k.g, k.b)) < 0.3 ? 0.5 : 0.0);
                }
            }
            if (t > best + 0.25) {
                best = t;
                bc = xs[c];
            }
        }
        body = bt(vec2(bc - 15.0 + l.x * 30.0, 120.0 + l.y * 30.0));
    } else if (mode == 14) {
        // the Mega Evolution button made whole: the game's own down to the
        // screen's edge, its face drawn on down and its ring closed below
        vec2 c = (q - box * 0.5) / p[24];
        float r = length(c);
        vec2 g = vec2(160.0, 224.0) + c;
        body = bt(vec2(g.x, min(g.y, 238.0)));
        if (g.y > 234.0) {
            vec3 sy;
            if (r < 41.5) {
                sy = bt(vec2(g.x, g.y > 229.5 ? 229.5 + (g.y - 229.5) * (8.5 / 36.0) : g.y));
                sy = mix(sy, vec3(dot(sy, vec3(0.299, 0.587, 0.114))), 0.8);
            } else {
                float a0 = asin(clamp(13.0 / r, -1.0, 1.0)), a1 = 3.14159265 - a0;
                sy = mix(bt(vec2(160.0 + r * cos(a0), 224.0 + r * sin(a0))), bt(vec2(160.0 + r * cos(a1), 224.0 + r * sin(a1))), smoothstep(a0, a1, atan(c.y, c.x)));
            }
            body = mix(body, sy, smoothstep(234.0, 238.0, g.y));
        }
    } else if (mode == 16) {
        // CharizardMT's refit of a button's own picture (usumfix's pan_artbody): the panel 24..27, gloss and shade
        // 28, 29; mirror 30, across 31 art pixels a pixel from column 32; row 33 (or less than 0: the rows spread),
        // down 34; the clean rectangle 35..38 folded back at its edges, the rows 39 to 40 left out
        float v = clamp((q.y - p[25]) / p[27], 0.0, 1.0), ay;
        float x0 = p[35], y0 = p[36], x1 = p[37], y1 = p[38], b0 = p[39], b1 = p[40];
        if (p[33] > -0.5) {
            ay = (p[33] + (q.y - p[25] - p[27] * 0.5) * p[34] - y0) / (y1 - y0);
            ay = y0 + (1.0 - abs(mod(ay, 2.0) - 1.0)) * (y1 - y0);
        } else {
            float top = b1 > b0 ? b0 - y0 : y1 - y0, bot = b1 > b0 ? y1 - b1 : 0.0, tt = v * (top + bot);
            ay = tt < top ? y0 + tt : b1 + (tt - top);
        }
        float dx = q.x - p[24] - p[26] * 0.5;
        float ax = abs(p[30]) > 0.5 ? p[32] + p[30] * abs(dx) * p[31] : p[32] + dx * p[31];
        ax = (ax - x0) / (x1 - x0);
        ax = x0 + (1.0 - abs(mod(ax, 2.0) - 1.0)) * (x1 - x0);
        body = bt(vec2(ax, ay));
        body += (1.0 - body) * p[28] * clamp(1.0 - v / 0.42, 0.0, 1.0);
        body *= 1.0 - p[29] * clamp((v - 0.55) / 0.45, 0.0, 1.0);
    } else if (mode == 17) {
        // usumfix's pan_body: a button's colours down the panel (24..27), gloss and shade 28, 29; from the game's
        // column (30: x 31 to 32, rows 33 to 34 less 35 to 36) or seven colours (31..51)
        float v = clamp((q.y - p[25]) / p[27], 0.0, 1.0);
        if (p[30] > 0.5) {
            // (as usumfix's grad_stops: the colour at seven heights, each across the column and 5 rows, eased between)
            float x0 = p[31], x1 = p[32], y0 = p[33], y1 = p[34], b0 = p[35], b1 = p[36];
            float top = b1 > b0 ? b0 - y0 : y1 - y0, bot = b1 > b0 ? y1 - b1 : 0.0;
            float k = v * 6.0;
            int i0 = int(min(floor(k), 5.0));
            float f = k - float(i0);
            f = f * f * (3.0 - 2.0 * f);
            vec3 cs[2];
            for (int e = 0; e < 2; e++) {
                float tt = float(i0 + e) / 6.0 * (top + bot);
                float ay = tt < top ? y0 + tt : b1 + (tt - top);
                float lo = tt < top ? y0 : b1, hi = tt < top ? (b1 > b0 ? b0 : y1) - 1.0 : y1 - 1.0;
                vec3 c = vec3(0.0);
                for (int j = 0; j < 3; j++) {
                    for (int i = 0; i < 3; i++) {
                        c += bt(vec2(mix(x0, x1, (float(i) + 0.5) / 3.0), clamp(ay + float(j - 1) * 2.0, lo, hi)));
                    }
                }
                cs[e] = c / 9.0;
            }
            body = mix(cs[0], cs[1], f);
        } else {
            vec3 st[7] = vec3[7](vec3(p[31], p[32], p[33]), vec3(p[34], p[35], p[36]), vec3(p[37], p[38], p[39]), vec3(p[40], p[41], p[42]),
                vec3(p[43], p[44], p[45]), vec3(p[46], p[47], p[48]), vec3(p[49], p[50], p[51]));
            float k = v * 6.0;
            int i = int(min(floor(k), 5.0));
            float f = k - float(i);
            f = f * f * (3.0 - 2.0 * f);
            body = mix(st[i], st[i + 1], f);
        }
        body += (1.0 - body) * p[28] * clamp(1.0 - v / 0.42, 0.0, 1.0);
        body *= 1.0 - p[29] * clamp((v - 0.55) / 0.45, 0.0, 1.0);
    } else if (mode == 18) {
        // a lettering's pill: its plate's colour, at four points of it (24..31)
        vec3 L = vec3(0.299, 0.587, 0.114), c0 = bt(pp(24)), c1 = bt(pp(26)), c2 = bt(pp(28)), c3 = bt(pp(30));
        vec3 m0 = dot(c0, L) < dot(c1, L) ? c0 : c1, m1 = dot(c2, L) < dot(c3, L) ? c2 : c3;
        body = dot(m0, L) < dot(m1, L) ? m0 : m1;
    } else if (mode == 12) {
        // (28: fading down to the colour at 29..31)
        body = p[28] > 0.5 ? mix(vec3(p[24], p[25], p[26]), vec3(p[29], p[30], p[31]), clamp(l.y, 0.0, 1.0)) : vec3(p[24], p[25], p[26]);
    } else if (mode == 5) {
        // a move's body: its light top, then its dark band
        float split = p[32];
        vec2 g = l.y < split ? mix(pp(24), pp(26), l.y / split) : mix(pp(28), pp(30), (l.y - split) / (1.0 - split));
        body = bt(g);
        line = bt(pp(33));
    } else {
        body = bt(mix(pp(24), pp(26), l));
    }
    // (76: usumfix's frame, its dark navy outside and its light line)
    if (line.r < 0.0) line = p[76] > 0.5 ? vec3(0.95, 0.98, 1.0) : mix(body, vec3(1.0), 0.55);
    vec3 light = mix(line, gc, glow);
    float tl = clamp(d + p[9] + p[10] + 0.5, 0.0, 1.0);
    float to = clamp(d + p[9] + 0.5, 0.0, 1.0);
    vec3 col = mix(mix(body, light, tl), p[76] > 0.5 ? vec3(0.05, 0.07, 0.15) : vec3(0.05, 0.04, 0.04), to);
    // (79: faded, as usumfix's moves behind a Z-move)
    color = vec4(col, clamp(0.5 - d, 0.0, 1.0) * (mode == 12 ? p[27] : 1.0) * (p[79] > 0.0 ? p[79] : 1.0));
}
)GLSL";
