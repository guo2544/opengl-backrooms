#version 330 core
in vec2 vUV;

uniform sampler2D uScene;
uniform vec2 uResolution;
uniform float uTime;

out vec4 FragColor;

float hash21(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main()
{
    vec2 uv = vUV;
    vec2 centered = uv - 0.5;
    float r2 = dot(centered, centered);

    // 轻微色差:边缘更明显
    vec2 ca = centered * (0.0016 + 0.0045 * r2);
    vec3 color;
    color.r = texture(uScene, uv + ca).r;
    color.g = texture(uScene, uv).g;
    color.b = texture(uScene, uv - ca).b;

    // 暗角:四周压暗,视线被挤向中央
    float r = length(centered) * 1.41421356;
    float vig = 1.0 - smoothstep(0.35, 1.05, r) * 0.62;
    color *= vig;

    // 胶片颗粒
    float grain = hash21(uv * uResolution + vec2(uTime * 61.0, uTime * 37.0)) - 0.5;
    color += grain * 0.030;

    // 轻微去饱和,降低"游戏感"
    float lum = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(color, vec3(lum), 0.16);

    // 暗部再压一点,让走廊尽头更沉
    color = color * (0.92 + 0.08 * smoothstep(0.0, 0.35, lum));

    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
