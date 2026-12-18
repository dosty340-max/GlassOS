#version 440
// One glass panel: soft shadow, tint, edge light. The blur itself comes from the compositor.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float margin;   // room around the panel for the shadow
    float radius;
    float shadow;   // 0..1
    vec2 size;      // whole item, margins included
    vec4 tint;      // premultiplied
    vec4 rim;       // premultiplied
};
const float N = 2.6; // corner exponent: 2 = circle, higher = squircle. Same value in glass.cpp

float outline(vec2 p, vec2 halfSize, float r) {
    vec2 q = abs(p) - halfSize + r;
    vec2 m = max(q, vec2(1e-4));
    return min(max(q.x, q.y), 0.0) + pow(pow(m.x, N) + pow(m.y, N), 1.0 / N) - r;
}

void main() {
    vec2 p = qt_TexCoord0 * size - size * 0.5;
    vec2 halfSize = size * 0.5 - margin;
    float r = min(radius, min(halfSize.x, halfSize.y));
    float d = outline(p, halfSize, r);
    float aa = max(fwidth(d), 1e-3);
    float inside = 1.0 - smoothstep(-aa, 0.0, d);

    float sd = max(outline(p - vec2(0.0, margin * 0.22), halfSize, r), 0.0);
    float sigma = max(margin * 0.36, 1e-3);
    float fade = 1.0 - smoothstep(margin * 0.6, margin, max(d, 0.0)); // never clip at the item edge
    float shade = shadow * exp(-sd * sd / (2.0 * sigma * sigma)) * fade * (1.0 - inside);

    vec2 n = normalize(vec2(dFdx(d), dFdy(d)) + 1e-6);
    float facing = abs(dot(n, normalize(vec2(-0.45, -0.9)))); // lit from top left, echoed bottom right
    float edge = smoothstep(-1.6, -0.5, d) * inside;
    float glow = exp(min(d, 0.0) / 7.0) * 0.16 * inside;
    float light = clamp(edge * (0.25 + 0.75 * facing * facing) + glow * facing, 0.0, 1.0);

    vec4 c = tint * inside;
    c = rim * light + c * (1.0 - rim.a * light);
    c += vec4(0.0, 0.0, 0.0, shade) * (1.0 - c.a);
    fragColor = c * qt_Opacity;
}
