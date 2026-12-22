#version 440

layout(location = 0) in vec2 vTexCoord;
layout(location = 1) in vec2 vPos;

layout(location = 0) out vec4 fragColor;

layout(binding = 1) uniform sampler2D source;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    vec2 itemSize;
};

float roundedBoxSDF(vec2 p, vec2 b, float r)
{
    float rr = min(r, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(rr);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rr;
}

void main()
{
    vec4 c = texture(source, vTexCoord);
    vec2 px = fwidth(vTexCoord);
    vec2 p = (vTexCoord - 0.5) / max(px, vec2(0.00001));
    vec2 b = 0.5 / max(px, vec2(0.00001));
    float rpx = radius > 0.0 ? radius : 40.0;
    float d = roundedBoxSDF(p, b, rpx);
    float mask = (1.0 - smoothstep(-0.75, 0.75, d)) * qt_Opacity;
    fragColor = vec4(c.rgb * mask, mask);
}
