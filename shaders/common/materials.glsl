// 各种表面的程序化材质(全部由世界坐标实时计算,不使用任何图片)
#ifndef MATERIALS_GLSL
#define MATERIALS_GLSL

#include "noise.glsl"

const int MAT_FLOOR   = 0;
const int MAT_WALL    = 1;
const int MAT_CEILING = 2;
const int MAT_PILLAR  = 3;
const int MAT_LAMP    = 4;

// 小地图专用材质(不受光照与雾影响)
const int MAT_MAP_FLOOR  = 5;
const int MAT_MAP_WALL   = 6;
const int MAT_MAP_MARKER = 7;

// 雾中剪影:几乎纯黑,且不受雾影响 → 远处像一团空洞
const int MAT_SHADOW = 8;

// ---------------- 地毯:潮斑 + 纤维 + 方格 ----------------
vec3 CarpetAlbedo(vec3 p)
{
    vec2 uv = p.xz;

    float fiber = 0.5 * vnoise2(uv * 45.0) + 0.5 * vnoise2(uv * 110.0);
    float stains = fbm2(uv * 0.28 + vec2(7.3, 1.9), 4);
    float damp = smoothstep(0.48, 0.78, stains);

    vec3 base = vec3(0.33, 0.29, 0.21);
    base = mix(base, vec3(0.19, 0.16, 0.11), damp * 0.85);
    base *= 0.82 + 0.34 * fiber;

    // 后室地毯常见的大方格花纹
    vec2 t = fract(uv * 0.5);
    float grid = smoothstep(0.0, 0.05, min(min(t.x, 1.0 - t.x), min(t.y, 1.0 - t.y)));
    base *= 0.94 + 0.06 * grid;

    return base;
}

// ---------------- 墙纸:竖条纹 + 底部受潮 ----------------
vec3 WallpaperAlbedo(vec3 p, vec3 n)
{
    // 墙面朝向不同,取水平方向那根轴当纹理坐标
    float u = (abs(n.x) > abs(n.z)) ? p.z : p.x;
    float v = p.y;

    // 竖条纹,周期约 0.42m
    float stripes = 0.5 + 0.5 * sin(u * (6.2831853 / 0.42));
    stripes = smoothstep(0.35, 0.65, stripes);

    vec3 base = mix(vec3(0.60, 0.56, 0.38), vec3(0.67, 0.63, 0.44), stripes);

    // 靠近地面的部分泛黄、起霉斑
    float damp = smoothstep(0.85, 0.0, v) * 0.55;
    float blot = fbm2(vec2(u * 1.5, v * 1.5) + 3.0, 4);
    base = mix(base, vec3(0.40, 0.34, 0.20), damp * 0.7);
    base = mix(base, vec3(0.44, 0.39, 0.25), smoothstep(0.58, 0.82, blot) * 0.35);

    // 纸质颗粒
    base *= 0.93 + 0.14 * vnoise2(vec2(u, v) * 70.0);

    return base;
}

// ---------------- 天花板:吸音板网格 + 污渍 ----------------
vec3 CeilingAlbedo(vec3 p)
{
    vec2 uv = p.xz;

    vec2 tile = fract(uv / 0.6);
    float edge = min(min(tile.x, 1.0 - tile.x), min(tile.y, 1.0 - tile.y));
    float seam = smoothstep(0.0, 0.04, edge);

    vec3 base = vec3(0.58, 0.57, 0.50);
    base = mix(base * 0.72, base, seam);

    float speckle = vnoise2(uv * 130.0);
    base *= 0.92 + 0.16 * speckle;

    float dirt = fbm2(uv * 0.7 + 5.0, 3);
    base = mix(base, vec3(0.42, 0.39, 0.31), smoothstep(0.62, 0.86, dirt) * 0.55);

    return base;
}

// ---------------- 柱子:刷漆混凝土 ----------------
vec3 ConcreteAlbedo(vec3 p)
{
    float g = fbm2(p.xz * 3.0 + p.y * 1.7, 3);
    vec3 base = vec3(0.46, 0.44, 0.35);
    base *= 0.90 + 0.20 * vnoise2(vec2(p.x + p.z, p.y) * 25.0);
    base = mix(base, vec3(0.33, 0.31, 0.25), smoothstep(0.5, 0.8, g) * 0.40);
    return base;
}

// ---------------- 灯管:自发光 ----------------
vec3 LampAlbedo(vec3 p)
{
    // 两端略暗,中间最亮
    float t = 1.0 - smoothstep(1.6, 2.4, abs(p.z));
    return mix(vec3(0.80, 0.78, 0.62), vec3(1.7, 1.62, 1.30), t);
}

// ---------------- 统一入口 ----------------
vec3 MaterialAlbedo(int material, vec3 p, vec3 n)
{
    if (material == MAT_FLOOR)   return CarpetAlbedo(p);
    if (material == MAT_WALL)    return WallpaperAlbedo(p, n);
    if (material == MAT_CEILING) return CeilingAlbedo(p);
    if (material == MAT_PILLAR)  return ConcreteAlbedo(p);
    if (material == MAT_LAMP)    return LampAlbedo(p);

    // 小地图(颜色已经是最终显示色)
    if (material == MAT_MAP_FLOOR)  return vec3(0.30, 0.31, 0.26);
    if (material == MAT_MAP_WALL)   return vec3(0.86, 0.84, 0.62);
    if (material == MAT_MAP_MARKER) return vec3(1.00, 0.30, 0.20);

    return vec3(0.5);
}

#endif
