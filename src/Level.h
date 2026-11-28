#ifndef LEVEL_H
#define LEVEL_H

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

#include "Geometry.h"

// 材质编号必须与 shaders/common/materials.glsl 中的常量一致
enum Material
{
    MAT_FLOOR = 0,
    MAT_WALL = 1,
    MAT_CEILING = 2,
    MAT_PILLAR = 3,
    MAT_LAMP = 4,

    // 小地图专用(不受光照与雾影响)
    MAT_MAP_FLOOR = 5,
    MAT_MAP_WALL = 6,
    MAT_MAP_MARKER = 7,

    // 雾中剪影(纯黑,不受雾影响)
    MAT_SHADOW = 8
};

// 格网式关卡:每格 4m。
// - `open`   : 该格是否是可行走区域
// - `linkX/Z`: 相邻两格之间是否真的开了门洞(没有门的边界是墙)
// - 地面高度由格点高度场给出,相邻格共享格点,所以地面连续、坡道可走;
//   墙和天花板都由同一高度场推出,因此不会掉出地面,也不会穿天花板。
class Level
{
public:
    int width = 0;
    int height = 0;
    float cellSize = 4.0f;
    float ceilingHeight = 3.0f;

    std::vector<std::uint8_t> open;
    std::vector<std::uint8_t> linkX;
    std::vector<std::uint8_t> linkZ;
    std::vector<float> cornerHeight;

    bool IsOpen(int i, int j) const
    {
        if (i < 0 || j < 0 || i >= width || j >= height)
            return false;
        return open[static_cast<size_t>(j) * width + i] != 0;
    }

    bool HasLinkX(int i, int j) const
    {
        if (i < 0 || j < 0 || i >= width || j >= height)
            return false;
        return linkX[static_cast<size_t>(j) * width + i] != 0;
    }

    bool HasLinkZ(int i, int j) const
    {
        if (i < 0 || j < 0 || i >= width || j >= height)
            return false;
        return linkZ[static_cast<size_t>(j) * width + i] != 0;
    }

    // 方向:0=+X 1=-X 2=+Z 3=-Z
    bool LinkedInDir(int i, int j, int d) const
    {
        switch (d)
        {
        case 0: return IsOpen(i, j) && IsOpen(i + 1, j) && HasLinkX(i, j);
        case 1: return IsOpen(i, j) && IsOpen(i - 1, j) && HasLinkX(i - 1, j);
        case 2: return IsOpen(i, j) && IsOpen(i, j + 1) && HasLinkZ(i, j);
        case 3: return IsOpen(i, j) && IsOpen(i, j - 1) && HasLinkZ(i, j - 1);
        default: return false;
        }
    }

    float CornerH(int i, int j) const
    {
        i = std::clamp(i, 0, width);
        j = std::clamp(j, 0, height);
        return cornerHeight[static_cast<size_t>(j) * (width + 1) + i];
    }

    float GroundHeight(float x, float z) const
    {
        const float u = x / cellSize;
        const float v = z / cellSize;

        int i = static_cast<int>(std::floor(u));
        int j = static_cast<int>(std::floor(v));
        i = std::clamp(i, 0, width - 1);
        j = std::clamp(j, 0, height - 1);

        const float fx = std::clamp(u - static_cast<float>(i), 0.0f, 1.0f);
        const float fz = std::clamp(v - static_cast<float>(j), 0.0f, 1.0f);

        const float h00 = CornerH(i, j);
        const float h10 = CornerH(i + 1, j);
        const float h01 = CornerH(i, j + 1);
        const float h11 = CornerH(i + 1, j + 1);

        const float hx0 = h00 + (h10 - h00) * fx;
        const float hx1 = h01 + (h11 - h01) * fx;
        return hx0 + (hx1 - hx0) * fz;
    }

    // 圆与"实心格 + 无门边界"是否相交
    bool Collides(float x, float z, float radius) const
    {
        // 1) 实心格
        const int i0 = static_cast<int>(std::floor((x - radius) / cellSize));
        const int i1 = static_cast<int>(std::floor((x + radius) / cellSize));
        const int j0 = static_cast<int>(std::floor((z - radius) / cellSize));
        const int j1 = static_cast<int>(std::floor((z + radius) / cellSize));

        for (int j = j0; j <= j1; ++j)
        {
            for (int i = i0; i <= i1; ++i)
            {
                if (IsOpen(i, j))
                    continue;

                const float minX = static_cast<float>(i) * cellSize;
                const float maxX = minX + cellSize;
                const float minZ = static_cast<float>(j) * cellSize;
                const float maxZ = minZ + cellSize;

                const float cx = std::clamp(x, minX, maxX);
                const float cz = std::clamp(z, minZ, maxZ);
                const float dx = x - cx;
                const float dz = z - cz;
                if (dx * dx + dz * dz < radius * radius)
                    return true;
            }
        }

        // 2) 当前格与相邻开放格之间没有门 → 那是一条零厚度墙
        const int ci = static_cast<int>(std::floor(x / cellSize));
        const int cj = static_cast<int>(std::floor(z / cellSize));
        if (!IsOpen(ci, cj))
            return true;

        const float minX = static_cast<float>(ci) * cellSize;
        const float maxX = minX + cellSize;
        const float minZ = static_cast<float>(cj) * cellSize;
        const float maxZ = minZ + cellSize;

        if (IsOpen(ci + 1, cj) && !HasLinkX(ci, cj) && (maxX - x) < radius)
            return true;
        if (IsOpen(ci - 1, cj) && !HasLinkX(ci - 1, cj) && (x - minX) < radius)
            return true;
        if (IsOpen(ci, cj + 1) && !HasLinkZ(ci, cj) && (maxZ - z) < radius)
            return true;
        if (IsOpen(ci, cj - 1) && !HasLinkZ(ci, cj - 1) && (z - minZ) < radius)
            return true;

        return false;
    }
};

// 出生点:挑一条最长的直走廊,朝向走廊方向,保证一开局就能看到纵深
struct SpawnView
{
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 forward = glm::vec3(0.0f, 0.0f, -1.0f);
    float yaw = -90.0f;
    int runCells = 0; // 这条走廊向前连续几格
};

inline SpawnView FindSpawnView(const Level& lvl)
{
    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    static const float yaws[4] = { 0.0f, 180.0f, 90.0f, -90.0f };

    int bestLen = -1;
    int bestI = lvl.width / 2;
    int bestJ = lvl.height / 2;
    int bestDir = 3;

    for (int j = 0; j < lvl.height; ++j)
    {
        for (int i = 0; i < lvl.width; ++i)
        {
            if (!lvl.IsOpen(i, j))
                continue;
            for (int d = 0; d < 4; ++d)
            {
                int len = 0;
                int ci = i;
                int cj = j;
                while (lvl.LinkedInDir(ci, cj, d))
                {
                    ci += dirs[d][0];
                    cj += dirs[d][1];
                    ++len;
                }
                if (len > bestLen)
                {
                    bestLen = len;
                    bestI = i;
                    bestJ = j;
                    bestDir = d;
                }
            }
        }
    }

    SpawnView view;
    const float x = (static_cast<float>(bestI) + 0.5f) * lvl.cellSize;
    const float z = (static_cast<float>(bestJ) + 0.5f) * lvl.cellSize;
    view.position = glm::vec3(x, lvl.GroundHeight(x, z), z);
    view.yaw = yaws[bestDir];
    view.forward = glm::vec3(static_cast<float>(dirs[bestDir][0]), 0.0f,
                             static_cast<float>(dirs[bestDir][1]));
    view.runCells = bestLen + 1;
    return view;
}

struct LevelStats
{
    int openCells = 0;
    int links = 0;
    int junctions = 0;
    int deadEnds = 0;
    int turns = 0;
    int straightRuns = 0;
};

inline int Degree(const Level& lvl, int i, int j)
{
    int d = 0;
    if (lvl.LinkedInDir(i, j, 0)) ++d;
    if (lvl.LinkedInDir(i, j, 1)) ++d;
    if (lvl.LinkedInDir(i, j, 2)) ++d;
    if (lvl.LinkedInDir(i, j, 3)) ++d;
    return d;
}

// ------------------------------------------------------------------ 生成
inline Level GenerateLevel(unsigned seed, LevelStats& stats, bool verbose = true)
{
    std::mt19937 rng(seed);
    auto randInt = [&rng](int lo, int hi)
    {
        std::uniform_int_distribution<int> d(lo, hi);
        return d(rng);
    };
    auto randFloat = [&rng](float lo, float hi)
    {
        std::uniform_real_distribution<float> d(lo, hi);
        return d(rng);
    };

    Level lvl;
    lvl.width = 22;
    lvl.height = 22;
    lvl.cellSize = 4.0f;
    lvl.ceilingHeight = 3.0f;

    const int W = lvl.width;
    const int H = lvl.height;

    lvl.open.assign(static_cast<size_t>(W) * H, 0);
    lvl.linkX.assign(static_cast<size_t>(W) * H, 0);
    lvl.linkZ.assign(static_cast<size_t>(W) * H, 0);
    lvl.cornerHeight.assign(static_cast<size_t>(W + 1) * (H + 1), 0.0f);

    // ---- 1. 全格开放,由后面的 DFS 生成主干(DFS 会访问到每一格,保证连通)----
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i)
            lvl.open[static_cast<size_t>(j) * W + i] = 1;

    // ---- 2. 房间:若干 2x2 / 3x2 的开阔区域 ----
    struct Room { int i0, j0, i1, j1; };
    std::vector<Room> rooms;
    for (int attempt = 0; attempt < 40 && rooms.size() < 5; ++attempt)
    {
        const int rw = randInt(2, 3);
        const int rh = 2;
        if (W - rw - 2 <= 1 || H - rh - 2 <= 1)
            break;
        const int i0 = randInt(1, W - rw - 2);
        const int j0 = randInt(1, H - rh - 2);

        bool overlap = false;
        for (const Room& r : rooms)
        {
            if (!(i0 + rw <= r.i0 || r.i1 < i0 || j0 + rh <= r.j0 || r.j1 < j0))
            {
                overlap = true;
                break;
            }
        }
        if (overlap)
            continue;

        rooms.push_back(Room{ i0, j0, i0 + rw - 1, j0 + rh - 1 });
        for (int j = j0; j <= j0 + rh - 1; ++j)
            for (int i = i0; i <= i0 + rw - 1; ++i)
                lvl.open[static_cast<size_t>(j) * W + i] = 1;
    }

    // ---- 3. 随机 DFS 生成连通主干 ----
    int startI = W / 2;
    int startJ = H / 2;
    for (int guard = 0; guard < 500; ++guard)
    {
        if (lvl.IsOpen(startI, startJ))
            break;
        startI = randInt(1, W - 2);
        startJ = randInt(1, H - 2);
    }

    std::vector<std::uint8_t> visited(static_cast<size_t>(W) * H, 0);
    std::vector<glm::ivec2> stack;
    stack.push_back(glm::ivec2(startI, startJ));
    visited[static_cast<size_t>(startJ) * W + startI] = 1;

    const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

    while (!stack.empty())
    {
        const glm::ivec2 cur = stack.back();

        std::vector<int> candidates;
        for (int d = 0; d < 4; ++d)
        {
            const int ni = cur.x + dirs[d][0];
            const int nj = cur.y + dirs[d][1];
            if (!lvl.IsOpen(ni, nj))
                continue;
            if (visited[static_cast<size_t>(nj) * W + ni])
                continue;
            candidates.push_back(d);
        }

        if (candidates.empty())
        {
            stack.pop_back();
            continue;
        }

        const int d = candidates[static_cast<size_t>(
            randInt(0, static_cast<int>(candidates.size()) - 1))];
        const int ni = cur.x + dirs[d][0];
        const int nj = cur.y + dirs[d][1];

        if (d == 0)      lvl.linkX[static_cast<size_t>(cur.y) * W + cur.x] = 1;
        else if (d == 1) lvl.linkX[static_cast<size_t>(cur.y) * W + (cur.x - 1)] = 1;
        else if (d == 2) lvl.linkZ[static_cast<size_t>(cur.y) * W + cur.x] = 1;
        else             lvl.linkZ[static_cast<size_t>(cur.y - 1) * W + cur.x] = 1;

        visited[static_cast<size_t>(nj) * W + ni] = 1;
        stack.push_back(glm::ivec2(ni, nj));
    }

    // ---- 4. 没被 DFS 走到的格子回填成实心,保证全图连通 ----
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i)
            if (lvl.open[static_cast<size_t>(j) * W + i] && !visited[static_cast<size_t>(j) * W + i])
                lvl.open[static_cast<size_t>(j) * W + i] = 0;

    // ---- 5. 房间内部全部打通,形成开阔空间 ----
    for (const Room& room : rooms)
    {
        for (int j = room.j0; j <= room.j1; ++j)
        {
            for (int i = room.i0; i <= room.i1; ++i)
            {
                if (!lvl.IsOpen(i, j))
                    continue;
                if (i < room.i1 && lvl.IsOpen(i + 1, j))
                    lvl.linkX[static_cast<size_t>(j) * W + i] = 1;
                if (j < room.j1 && lvl.IsOpen(i, j + 1))
                    lvl.linkZ[static_cast<size_t>(j) * W + i] = 1;
            }
        }
    }

    // ---- 6. 随机加环,避免全是死路 ----
    for (int attempt = 0; attempt < 200; ++attempt)
    {
        const int i = randInt(0, W - 2);
        const int j = randInt(0, H - 2);
        if (!lvl.IsOpen(i, j))
            continue;

        if (randFloat(0.0f, 1.0f) < 0.5f)
        {
            if (lvl.IsOpen(i + 1, j) && !lvl.HasLinkX(i, j))
                lvl.linkX[static_cast<size_t>(j) * W + i] = 1;
        }
        else
        {
            if (lvl.IsOpen(i, j + 1) && !lvl.HasLinkZ(i, j))
                lvl.linkZ[static_cast<size_t>(j) * W + i] = 1;
        }
    }

    // ---- 6.5 修剪死胡同:DFS 迷宫会留下大量回头路,剪掉一半让走廊更连贯 ----
    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            if (!lvl.IsOpen(i, j) || Degree(lvl, i, j) != 1)
                continue;
            if (randFloat(0.0f, 1.0f) > 0.55f)
                continue;

            const size_t idx = static_cast<size_t>(j) * W + i;
            // 断开它与唯一邻居之间的门,然后把这一格填实
            if (lvl.HasLinkX(i, j)) lvl.linkX[idx] = 0;
            if (i > 0 && lvl.HasLinkX(i - 1, j)) lvl.linkX[static_cast<size_t>(j) * W + (i - 1)] = 0;
            if (lvl.HasLinkZ(i, j)) lvl.linkZ[idx] = 0;
            if (j > 0 && lvl.HasLinkZ(i, j - 1)) lvl.linkZ[static_cast<size_t>(j - 1) * W + i] = 0;
            lvl.open[idx] = 0;
        }
    }

    // ---- 7. 格点高度场:连绵的坡道与平地 ----
    for (int j = 0; j <= H; ++j)
    {
        for (int i = 0; i <= W; ++i)
        {
            const float fi = static_cast<float>(i);
            const float fj = static_cast<float>(j);
            const float h = 1.10f * std::sin(fi * 0.16f) * std::cos(fj * 0.13f)
                          + 0.55f * std::sin((fi + fj) * 0.09f + 1.7f);
            lvl.cornerHeight[static_cast<size_t>(j) * (W + 1) + i] = h;
        }
    }

    // ---- 8. 统计 ----
    stats = LevelStats{};
    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            if (!lvl.IsOpen(i, j))
                continue;
            ++stats.openCells;

            const int deg = Degree(lvl, i, j);
            if (deg >= 3) ++stats.junctions;
            if (deg == 1) ++stats.deadEnds;

            if (deg == 2)
            {
                const bool straightX = lvl.LinkedInDir(i, j, 0) && lvl.LinkedInDir(i, j, 1);
                const bool straightZ = lvl.LinkedInDir(i, j, 2) && lvl.LinkedInDir(i, j, 3);
                if (straightX || straightZ)
                    ++stats.straightRuns;
                else
                    ++stats.turns;
            }
        }
    }
    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            if (lvl.HasLinkX(i, j)) ++stats.links;
            if (lvl.HasLinkZ(i, j)) ++stats.links;
        }
    }

    if (verbose)
    {
        std::printf("Level seed=%u  %dx%d cells, %.0fm x %.0fm\n",
                    seed, W, H, W * lvl.cellSize, H * lvl.cellSize);
        std::printf("  open=%d links=%d junctions=%d deadEnds=%d turns=%d straight=%d\n",
                    stats.openCells, stats.links, stats.junctions, stats.deadEnds,
                    stats.turns, stats.straightRuns);
        std::printf("  check corridors>=6: %s | branch>=1: %s\n",
                    stats.links >= 6 ? "OK" : "FAIL",
                    stats.junctions >= 1 ? "OK" : "FAIL");
    }

    return lvl;
}

// 文本版地图,方便在没有图形界面的情况下验证布局
inline void PrintMap(const Level& lvl)
{
    for (int j = 0; j < lvl.height; ++j)
    {
        // 第一行:格子与水平门
        for (int i = 0; i < lvl.width; ++i)
        {
            std::printf(lvl.IsOpen(i, j) ? "O" : "#");
            if (i + 1 < lvl.width)
                std::printf(lvl.LinkedInDir(i, j, 0) ? " " : "|");
        }
        std::printf("\n");
        // 第二行:垂直门
        if (j + 1 < lvl.height)
        {
            for (int i = 0; i < lvl.width; ++i)
            {
                const bool down = lvl.LinkedInDir(i, j, 2);
                std::printf(down ? " " : "-");
                if (i + 1 < lvl.width)
                    std::printf("+");
            }
            std::printf("\n");
        }
    }
}

// ------------------------------------------------------------------ 几何
inline void BuildLevelGeometry(const Level& lvl, SceneBuilder& scene,
                               std::vector<glm::vec3>& lampPositions)
{
    const float C = lvl.cellSize;
    const float CEIL = lvl.ceilingHeight;

    for (int j = 0; j < lvl.height; ++j)
    {
        for (int i = 0; i < lvl.width; ++i)
        {
            if (!lvl.IsOpen(i, j))
                continue;

            const float x0 = static_cast<float>(i) * C;
            const float x1 = x0 + C;
            const float z0 = static_cast<float>(j) * C;
            const float z1 = z0 + C;

            const float h00 = lvl.CornerH(i, j);
            const float h10 = lvl.CornerH(i + 1, j);
            const float h01 = lvl.CornerH(i, j + 1);
            const float h11 = lvl.CornerH(i + 1, j + 1);

            // 地面
            scene.Quad(MAT_FLOOR,
                       glm::vec3(x0, h00, z0), glm::vec3(x1, h10, z0),
                       glm::vec3(x1, h11, z1), glm::vec3(x0, h01, z1),
                       glm::vec3(0, 1, 0));

            // 天花板
            scene.Quad(MAT_CEILING,
                       glm::vec3(x0, h00 + CEIL, z0), glm::vec3(x1, h10 + CEIL, z0),
                       glm::vec3(x1, h11 + CEIL, z1), glm::vec3(x0, h01 + CEIL, z1),
                       glm::vec3(0, -1, 0));

            // 墙:只有在"没有门"的边界上才立墙
            if (!lvl.LinkedInDir(i, j, 1))
            {
                scene.Quad(MAT_WALL,
                           glm::vec3(x0, h00 - 0.6f, z0), glm::vec3(x0, h01 - 0.6f, z1),
                           glm::vec3(x0, h01 + CEIL, z1), glm::vec3(x0, h00 + CEIL, z0),
                           glm::vec3(1, 0, 0));
            }
            if (!lvl.LinkedInDir(i, j, 0))
            {
                scene.Quad(MAT_WALL,
                           glm::vec3(x1, h11 - 0.6f, z1), glm::vec3(x1, h10 - 0.6f, z0),
                           glm::vec3(x1, h10 + CEIL, z0), glm::vec3(x1, h11 + CEIL, z1),
                           glm::vec3(-1, 0, 0));
            }
            if (!lvl.LinkedInDir(i, j, 3))
            {
                scene.Quad(MAT_WALL,
                           glm::vec3(x1, h10 - 0.6f, z0), glm::vec3(x0, h00 - 0.6f, z0),
                           glm::vec3(x0, h00 + CEIL, z0), glm::vec3(x1, h10 + CEIL, z0),
                           glm::vec3(0, 0, 1));
            }
            if (!lvl.LinkedInDir(i, j, 2))
            {
                scene.Quad(MAT_WALL,
                           glm::vec3(x0, h01 - 0.6f, z1), glm::vec3(x1, h11 - 0.6f, z1),
                           glm::vec3(x1, h11 + CEIL, z1), glm::vec3(x0, h01 + CEIL, z1),
                           glm::vec3(0, 0, -1));
            }

            // 灯管:每 3 格一盏,位置同时作为点光源
            if (i % 3 == 0 && j % 3 == 0)
            {
                const float cx = (x0 + x1) * 0.5f;
                const float cz = (z0 + z1) * 0.5f;
                const float hc = (h00 + h10 + h01 + h11) * 0.25f;
                const float lampY = hc + CEIL - 0.06f;

                scene.Quad(MAT_LAMP,
                           glm::vec3(cx - 0.6f, lampY, cz + 0.3f), glm::vec3(cx + 0.6f, lampY, cz + 0.3f),
                           glm::vec3(cx + 0.6f, lampY, cz - 0.3f), glm::vec3(cx - 0.6f, lampY, cz - 0.3f),
                           glm::vec3(0, -1, 0));

                lampPositions.push_back(glm::vec3(cx, hc + CEIL - 0.25f, cz));
            }

            // ---- 小地图几何(俯视平面,与房间几何分开的材质组)----
            const float MAP_FLOOR_Y = 0.0f;
            const float MAP_WALL_Y = 0.02f;
            const float MAP_T = 0.35f;

            scene.Quad(MAT_MAP_FLOOR,
                       glm::vec3(x0, MAP_FLOOR_Y, z0), glm::vec3(x1, MAP_FLOOR_Y, z0),
                       glm::vec3(x1, MAP_FLOOR_Y, z1), glm::vec3(x0, MAP_FLOOR_Y, z1),
                       glm::vec3(0, 1, 0));

            if (!lvl.LinkedInDir(i, j, 1))
            {
                scene.Quad(MAT_MAP_WALL,
                           glm::vec3(x0 - MAP_T, MAP_WALL_Y, z0 - MAP_T), glm::vec3(x0 + MAP_T, MAP_WALL_Y, z0 - MAP_T),
                           glm::vec3(x0 + MAP_T, MAP_WALL_Y, z1 + MAP_T), glm::vec3(x0 - MAP_T, MAP_WALL_Y, z1 + MAP_T),
                           glm::vec3(0, 1, 0));
            }
            if (!lvl.LinkedInDir(i, j, 0))
            {
                scene.Quad(MAT_MAP_WALL,
                           glm::vec3(x1 - MAP_T, MAP_WALL_Y, z0 - MAP_T), glm::vec3(x1 + MAP_T, MAP_WALL_Y, z0 - MAP_T),
                           glm::vec3(x1 + MAP_T, MAP_WALL_Y, z1 + MAP_T), glm::vec3(x1 - MAP_T, MAP_WALL_Y, z1 + MAP_T),
                           glm::vec3(0, 1, 0));
            }
            if (!lvl.LinkedInDir(i, j, 3))
            {
                scene.Quad(MAT_MAP_WALL,
                           glm::vec3(x0 - MAP_T, MAP_WALL_Y, z0 - MAP_T), glm::vec3(x1 + MAP_T, MAP_WALL_Y, z0 - MAP_T),
                           glm::vec3(x1 + MAP_T, MAP_WALL_Y, z0 + MAP_T), glm::vec3(x0 - MAP_T, MAP_WALL_Y, z0 + MAP_T),
                           glm::vec3(0, 1, 0));
            }
            if (!lvl.LinkedInDir(i, j, 2))
            {
                scene.Quad(MAT_MAP_WALL,
                           glm::vec3(x0 - MAP_T, MAP_WALL_Y, z1 - MAP_T), glm::vec3(x1 + MAP_T, MAP_WALL_Y, z1 - MAP_T),
                           glm::vec3(x1 + MAP_T, MAP_WALL_Y, z1 + MAP_T), glm::vec3(x0 - MAP_T, MAP_WALL_Y, z1 + MAP_T),
                           glm::vec3(0, 1, 0));
            }
        }
    }
}

#endif
