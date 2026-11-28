#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;

uniform vec3 uViewPos;
uniform vec3 uLightPos;
uniform vec3 uLightColor;

out vec4 FragColor;

void main()
{
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uLightPos - vWorldPos);
    float dist = length(uLightPos - vWorldPos);

    // 距离衰减(后室灯光偏软,常数项小一些)
    float attenuation = 1.0 / (1.0 + 0.05 * dist + 0.010 * dist * dist);

    float diff = max(dot(N, L), 0.0);
    vec3 ambient = 0.30 * vColor;
    vec3 diffuse = diff * attenuation * uLightColor * vColor;

    vec3 color = ambient + diffuse;

    // 简单的 gamma 校正,避免中间调发闷
    color = pow(color, vec3(1.0 / 2.2));

    FragColor = vec4(color, 1.0);
}
