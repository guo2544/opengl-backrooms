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

out vec4 FragColor;

void main()
{
    vec3 N = normalize(vNormal);
    vec3 albedo = MaterialAlbedo(uMaterial, vWorldPos, N);

    // 灯管自发光,不参与光照计算
    if (uMaterial == MAT_LAMP)
    {
        FragColor = vec4(pow(albedo, vec3(1.0 / 2.2)), 1.0);
        return;
    }

    vec3 lightAccum = vec3(0.0);
    for (int i = 0; i < uLightCount; ++i)
    {
        vec3 toLight = uLightPos[i] - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 1e-4);

        // 距离衰减:让灯下形成光池,远处自然沉入黑暗
        float attenuation = 1.0 / (1.0 + 0.12 * dist + 0.018 * dist * dist);

        float diff = max(dot(N, L), 0.0);
        // 少量半兰伯特填充,避免背光面纯黑
        diff = mix(diff, diff * 0.5 + 0.5, 0.15);

        lightAccum += uLightColor[i] * attenuation * diff;
    }

    vec3 ambient = 0.07 * albedo;
    vec3 color = ambient + albedo * lightAccum;
    color = pow(color, vec3(1.0 / 2.2));

    FragColor = vec4(color, 1.0);
}
