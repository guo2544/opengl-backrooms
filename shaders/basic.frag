#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;

#include "common/materials.glsl"

uniform int uMaterial;
uniform int uLightCount;
uniform vec3 uLightPos[8];
uniform vec3 uLightColor[8];
uniform vec3 uViewPos;

// 雾(线性衰减的指数雾)
uniform vec3 uFogColor;
uniform float uFogDensity;

out vec4 FragColor;

void main()
{
    vec3 N = normalize(vNormal);
    vec3 albedo = MaterialAlbedo(uMaterial, vWorldPos, N);

    // 灯管自发光,不参与光照
    if (uMaterial == MAT_LAMP)
    {
        FragColor = vec4(pow(albedo, vec3(1.0 / 2.2)), 1.0);
        return;
    }

    // 雾中剪影:纯黑且不受雾影响,远处看就是一团人形空洞
    if (uMaterial == MAT_SHADOW)
    {
        FragColor = vec4(0.012, 0.012, 0.016, 1.0);
        return;
    }

    // 小地图材质:直接输出最终颜色,不受光照和雾影响
    if (uMaterial >= MAT_MAP_FLOOR && uMaterial <= MAT_MAP_MARKER)
    {
        FragColor = vec4(albedo, 1.0);
        return;
    }

    vec3 lightAccum = vec3(0.0);
    for (int i = 0; i < uLightCount; ++i)
    {
        vec3 toLight = uLightPos[i] - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 1e-4);

        // 距离衰减:灯下形成光池,远处自然沉入黑暗
        float attenuation = 1.0 / (1.0 + 0.12 * dist + 0.018 * dist * dist);

        float diff = max(dot(N, L), 0.0);
        diff = mix(diff, diff * 0.5 + 0.5, 0.15);

        lightAccum += uLightColor[i] * attenuation * diff;
    }

    vec3 ambient = 0.07 * albedo;
    vec3 color = ambient + albedo * lightAccum;
    color = pow(color, vec3(1.0 / 2.2));

    // 指数雾:远处走廊被雾吞没,同时掩盖关卡边界
    float viewDist = length(vWorldPos - uViewPos);
    float fogAmount = clamp(1.0 - exp(-viewDist * uFogDensity), 0.0, 1.0);
    color = mix(color, uFogColor, fogAmount);

    FragColor = vec4(color, 1.0);
}
