#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

// windows.h 会定义 min/max 宏,和 std::min/std::max 冲突,必须关掉
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

#include "Camera.h"
#include "Level.h"
#include "Mesh.h"
#include "Shader.h"

// ---------------------------------------------------------------- 常量
static const unsigned int SCR_WIDTH = 1280;
static const unsigned int SCR_HEIGHT = 720;

static const float EYE_HEIGHT = 1.65f;   // 眼高
static const float BODY_RADIUS = 0.35f;  // 碰撞半径
static const int MAX_LIGHTS = 8;         // 与着色器里的数组长度一致

// ---------------------------------------------------------------- 全局状态
static Camera camera(glm::vec3(0.0f, EYE_HEIGHT, 0.0f));
static float lastX = SCR_WIDTH / 2.0f;
static float lastY = SCR_HEIGHT / 2.0f;
static bool firstMouse = true;

// ---------------------------------------------------------------- 回调
static void framebuffer_size_callback(GLFWwindow* /*window*/, int width, int height)
{
    glViewport(0, 0, width, height);
}

static void mouse_callback(GLFWwindow* /*window*/, double xpos, double ypos)
{
    if (firstMouse)
    {
        lastX = static_cast<float>(xpos);
        lastY = static_cast<float>(ypos);
        firstMouse = false;
        return;
    }

    const float xoffset = static_cast<float>(xpos) - lastX;
    const float yoffset = lastY - static_cast<float>(ypos);
    lastX = static_cast<float>(xpos);
    lastY = static_cast<float>(ypos);

    camera.ProcessMouseMovement(xoffset, yoffset);
}

// 纯几何的位移解算:撞墙时该轴停住、另一轴继续 → 沿墙滑动而不是卡死
static glm::vec3 ResolveMovement(const Level& level, const glm::vec3& start, const glm::vec3& delta)
{
    glm::vec3 pos = start;
    if (!level.Collides(pos.x + delta.x, pos.z, BODY_RADIUS))
        pos.x += delta.x;
    if (!level.Collides(pos.x, pos.z + delta.z, BODY_RADIUS))
        pos.z += delta.z;

    // 眼高始终钉在地面上 → 不会掉出地面,也不会穿天花板
    pos.y = level.GroundHeight(pos.x, pos.z) + EYE_HEIGHT;
    return pos;
}

// ---------------------------------------------------------------- 移动 + 碰撞
static void MoveWithCollision(GLFWwindow* window, const Level& level, float deltaTime, bool allowInput)
{
    const glm::vec3 start = camera.Position;
    glm::vec3 total(0.0f);

    if (allowInput)
    {
        const float sprint = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ? 2.0f : 1.0f;
        camera.MovementSpeed = 3.2f * sprint;

        // 用 Camera 自带的移动算出理想位移,再交给碰撞处理
        auto accumulate = [&](int key, Camera_Movement dir)
        {
            if (glfwGetKey(window, key) != GLFW_PRESS)
                return;
            camera.Position = start + total;
            camera.ProcessKeyboard(dir, deltaTime);
            total = camera.Position - start;
        };

        accumulate(GLFW_KEY_W, FORWARD);
        accumulate(GLFW_KEY_S, BACKWARD);
        accumulate(GLFW_KEY_A, LEFT);
        accumulate(GLFW_KEY_D, RIGHT);
    }

    camera.Position = ResolveMovement(level, start, total);
}

// ---------------------------------------------------------------- 截图
static bool SaveBMP(const std::string& path, int width, int height,
                    const std::vector<unsigned char>& bgrBottomUp)
{
    const int rowBytes = (width * 3 + 3) & ~3;
    const int imageSize = rowBytes * height;
    const int fileSize = 54 + imageSize;

    unsigned char header[54] = {0};
    header[0] = 'B';
    header[1] = 'M';
    std::memcpy(&header[2], &fileSize, 4);
    const int offset = 54;
    std::memcpy(&header[10], &offset, 4);
    const int dibSize = 40;
    std::memcpy(&header[14], &dibSize, 4);
    std::memcpy(&header[18], &width, 4);
    std::memcpy(&header[22], &height, 4);
    const unsigned short planes = 1;
    const unsigned short bpp = 24;
    std::memcpy(&header[26], &planes, 2);
    std::memcpy(&header[28], &bpp, 2);
    std::memcpy(&header[34], &imageSize, 4);

    std::ofstream file(path, std::ios::binary);
    if (!file)
    {
        std::cout << "Failed to open screenshot file: " << path << std::endl;
        return false;
    }
    file.write(reinterpret_cast<const char*>(header), 54);

    std::vector<unsigned char> row(static_cast<size_t>(rowBytes), 0);
    for (int y = 0; y < height; ++y)
    {
        const unsigned char* src = &bgrBottomUp[static_cast<size_t>(y) * width * 3];
        std::memcpy(row.data(), src, static_cast<size_t>(width) * 3);
        file.write(reinterpret_cast<const char*>(row.data()), rowBytes);
    }
    return true;
}

// ---------------------------------------------------------------- 后处理
// 离屏渲染目标:场景先画进纹理,再由后处理着色器输出到屏幕
struct PostTarget
{
    unsigned int fbo = 0;
    unsigned int color = 0;
    unsigned int depth = 0;
    int width = 0;
    int height = 0;

    void Resize(int w, int h)
    {
        if (w == width && h == height)
            return;

        if (fbo == 0)
        {
            glGenFramebuffers(1, &fbo);
            glGenTextures(1, &color);
            glGenRenderbuffers(1, &depth);
        }

        glBindTexture(GL_TEXTURE_2D, color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);

        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cout << "Post-processing framebuffer is incomplete!" << std::endl;

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        width = w;
        height = h;
    }
};

// 灯管频闪:只有少数"坏灯管"会闪,其余稳定发光。
// 这样局部会突然变暗,但绝不会整屏闪烁(题目禁止突然全屏强闪)。
static float LampFlicker(int lampIndex, float time)
{
    if ((lampIndex % 6) != 2)
        return 1.0f;

    const float bucket = std::floor(time * 6.0f);
    float n = std::fmod(std::sin(bucket * 12.9898f + static_cast<float>(lampIndex) * 78.233f) * 43758.5453f, 1.0f);
    if (n < 0.0f)
        n += 1.0f;

    if (n < 0.18f)
        return 0.35f; // 骤暗,但不至于全黑

    return 0.95f + 0.05f * std::sin(time * 1.9f + static_cast<float>(lampIndex));
}

// ---------------------------------------------------------------- 截图选点
// 自动挑出几个有代表性的机位(出生点、岔口、大厅、坡道、暗角、死胡同、灯下),
// 每行输出 "名字 x z yaw",配合 --pos/--yaw/--shot 批量出图。
// 选点规则里带了"视线够长"的约束,避免拍到贴脸的墙。
static void BestView(const Level& level, int i, int j, float& yaw, int& run)
{
    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    static const float yaws[4] = { 0.0f, 180.0f, 90.0f, -90.0f };

    int bestLen = -1;
    int bestDir = 0;
    for (int d = 0; d < 4; ++d)
    {
        int len = 0;
        int ci = i;
        int cj = j;
        while (level.LinkedInDir(ci, cj, d))
        {
            ci += dirs[d][0];
            cj += dirs[d][1];
            ++len;
        }
        if (len > bestLen)
        {
            bestLen = len;
            bestDir = d;
        }
    }
    yaw = yaws[bestDir];
    run = (bestLen < 0) ? 0 : bestLen;
}

static void PrintTourSpots(const Level& level)
{
    const float C = level.cellSize;
    auto center = [&](int i) { return (static_cast<float>(i) + 0.5f) * C; };

    const SpawnView spawn = FindSpawnView(level);
    std::printf("%-10s %.1f %.1f %.1f\n", "spawn",
                spawn.position.x, spawn.position.z, spawn.yaw);

    int junctionI = -1, junctionJ = -1, junctionRun = -1;
    int hallI = -1, hallJ = -1, hallScore = -1;
    int rampI = -1, rampJ = -1;
    float rampBest = -1.0f;
    int darkI = -1, darkJ = -1, darkRun = -1;
    float darkBest = -1.0f;
    int deadI = -1, deadJ = -1, deadRun = -1;
    int lampI = -1, lampJ = -1, lampRun = -1;

    for (int j = 0; j < level.height; ++j)
    {
        for (int i = 0; i < level.width; ++i)
        {
            if (!level.IsOpen(i, j))
                continue;

            float yaw = 0.0f;
            int run = 0;
            BestView(level, i, j, yaw, run);
            const int deg = Degree(level, i, j);

            // 岔口:向三个以上方向开口,且往前至少能看 3 格
            if (deg >= 3 && run >= 3 && run > junctionRun)
            {
                junctionRun = run;
                junctionI = i;
                junctionJ = j;
            }

            // 大厅:5x5 内开放格最多,同时要求视线不短
            int openAround = 0;
            for (int dj = -2; dj <= 2; ++dj)
                for (int di = -2; di <= 2; ++di)
                    if (level.IsOpen(i + di, j + dj))
                        ++openAround;
            if (run >= 2 && openAround > hallScore)
            {
                hallScore = openAround;
                hallI = i;
                hallJ = j;
            }

            // 坡道:格子四角高度差最大
            const float h00 = level.CornerH(i, j);
            const float h10 = level.CornerH(i + 1, j);
            const float h01 = level.CornerH(i, j + 1);
            const float h11 = level.CornerH(i + 1, j + 1);
            const float hi = std::max(std::max(h00, h10), std::max(h01, h11));
            const float lo = std::min(std::min(h00, h10), std::min(h01, h11));
            if (hi - lo > rampBest)
            {
                rampBest = hi - lo;
                rampI = i;
                rampJ = j;
            }

            // 暗角:离最近的灯最远(要求有走廊可看)
            const float cx = center(i);
            const float cz = center(j);
            float nearestLamp = 1e9f;
            for (int lj = 0; lj < level.height; lj += 3)
            {
                for (int li = 0; li < level.width; li += 3)
                {
                    if (!level.IsOpen(li, lj))
                        continue;
                    const float dx = center(li) - cx;
                    const float dz = center(lj) - cz;
                    nearestLamp = std::min(nearestLamp, std::sqrt(dx * dx + dz * dz));
                }
            }
            if (run >= 2 && nearestLamp > darkBest)
            {
                darkBest = nearestLamp;
                darkI = i;
                darkJ = j;
                darkRun = run;
            }

            // 死胡同:只有一条出口,但回望能看到较长的走廊
            if (deg == 1 && run > deadRun)
            {
                deadRun = run;
                deadI = i;
                deadJ = j;
            }

            // 灯下:挑一盏前面有 2 格以上走廊的灯
            if (i % 3 == 0 && j % 3 == 0 && run >= 2 && run > lampRun)
            {
                lampRun = run;
                lampI = i;
                lampJ = j;
            }
        }
    }

    auto emit = [&](const char* name, int i, int j)
    {
        if (i < 0 || j < 0)
            return;
        float yaw = 0.0f;
        int run = 0;
        BestView(level, i, j, yaw, run);
        std::printf("%-10s %.1f %.1f %.1f\n", name, center(i), center(j), yaw);
    };

    emit("junction", junctionI, junctionJ);
    emit("hall", hallI, hallJ);
    emit("ramp", rampI, rampJ);
    emit("dark", darkI, darkJ);
    emit("deadend", deadI, deadJ);

    // 灯下:沿灯所在走廊后退两格,回望灯管
    if (lampI >= 0)
    {
        float yaw = 0.0f;
        int run = 0;
        BestView(level, lampI, lampJ, yaw, run);

        const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
        int d = (yaw == 0.0f) ? 0 : (yaw == 180.0f ? 1 : (yaw == 90.0f ? 2 : 3));

        // 后退到走廊里,再回头看向灯(方向正好相反)
        const int ci = lampI + dirs[d][0] * 2;
        const int cj = lampJ + dirs[d][1] * 2;
        const float lookBackYaw = (d == 0) ? 180.0f
                                : (d == 1) ? 0.0f
                                : (d == 2) ? -90.0f
                                           : 90.0f;
        if (level.IsOpen(ci, cj))
        {
            std::printf("%-10s %.1f %.1f %.1f\n", "lamp",
                        center(ci), center(cj), lookBackYaw);
        }
    }
}

// ---------------------------------------------------------------- 资源路径
// 先按当前工作目录找(直接双击 exe 的情形),找不到再按 exe 所在目录找
// (从 Visual Studio 里 F5 调试时,工作目录往往不是 exe 目录)。
static std::string ResolveResource(const std::string& relative)
{
    std::ifstream probe(relative);
    if (probe.good())
        return relative;

    char exePath[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string dir(exePath);
    const size_t slash = dir.find_last_of("\\/");
    if (slash != std::string::npos)
        dir = dir.substr(0, slash);

    const std::string candidate = dir + "/" + relative;
    std::ifstream probe2(candidate);
    if (probe2.good())
        return candidate;

    return relative; // 都找不到时原样返回,交给加载器报错
}

// ---------------------------------------------------------------- 无头自检
// 不开窗口,直接验证:图连通、不会穿墙、不会掉出地面、不会穿天花板
static int RunSelfTest(unsigned seed)
{
    LevelStats stats;
    Level level = GenerateLevel(seed, stats, true);

    const int W = level.width;
    const int H = level.height;

    // ---- 1. 连通性:BFS 从出生格出发应当覆盖全部可走格 ----
    const SpawnView view = FindSpawnView(level);
    const int si = static_cast<int>(std::floor(view.position.x / level.cellSize));
    const int sj = static_cast<int>(std::floor(view.position.z / level.cellSize));

    std::vector<std::uint8_t> reached(static_cast<size_t>(W) * H, 0);
    std::vector<glm::ivec2> queue;
    queue.push_back(glm::ivec2(si, sj));
    reached[static_cast<size_t>(sj) * W + si] = 1;
    int reachedCount = 1;

    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    for (size_t qi = 0; qi < queue.size(); ++qi)
    {
        const glm::ivec2 c = queue[qi];
        for (int d = 0; d < 4; ++d)
        {
            if (!level.LinkedInDir(c.x, c.y, d))
                continue;
            const int ni = c.x + dirs[d][0];
            const int nj = c.y + dirs[d][1];
            if (ni < 0 || nj < 0 || ni >= W || nj >= H)
                continue;
            if (reached[static_cast<size_t>(nj) * W + ni])
                continue;
            reached[static_cast<size_t>(nj) * W + ni] = 1;
            ++reachedCount;
            queue.push_back(glm::ivec2(ni, nj));
        }
    }

    // ---- 2. 随机游走 2 万步,检查是否穿墙 / 掉出地面 ----
    std::mt19937 rng(seed ^ 0x9e3779b9u);
    std::uniform_real_distribution<float> angleDist(0.0f, 6.2831853f);

    glm::vec3 pos = view.position;
    pos.y = level.GroundHeight(pos.x, pos.z) + EYE_HEIGHT;

    const float stepLen = 3.2f / 60.0f;
    int wallViolations = 0;
    int groundViolations = 0;
    float maxStepRise = 0.0f;

    for (int step = 0; step < 20000; ++step)
    {
        const float a = angleDist(rng);
        const glm::vec3 delta(std::cos(a) * stepLen, 0.0f, std::sin(a) * stepLen);
        const glm::vec3 next = ResolveMovement(level, pos, delta);

        maxStepRise = std::max(maxStepRise, std::fabs(next.y - pos.y));
        pos = next;

        if (level.Collides(pos.x, pos.z, BODY_RADIUS))
            ++wallViolations;

        const int ci = static_cast<int>(std::floor(pos.x / level.cellSize));
        const int cj = static_cast<int>(std::floor(pos.z / level.cellSize));
        if (!level.IsOpen(ci, cj))
            ++wallViolations;

        const float ground = level.GroundHeight(pos.x, pos.z);
        if (std::fabs(pos.y - (ground + EYE_HEIGHT)) > 1e-3f)
            ++groundViolations;
    }

    // ---- 3. 天花板净空:眼高 + 层高是常量,这里确认一下数值 ----
    const float headroom = level.ceilingHeight - EYE_HEIGHT;

    std::printf("\n--- self test (seed %u) ---\n", seed);
    std::printf("  connectivity : %d / %d open cells reachable  [%s]\n",
                reachedCount, stats.openCells,
                reachedCount == stats.openCells ? "PASS" : "FAIL");
    std::printf("  wall clipping: %d violations in 20000 steps  [%s]\n",
                wallViolations, wallViolations == 0 ? "PASS" : "FAIL");
    std::printf("  ground/eye   : %d violations  [%s]\n",
                groundViolations, groundViolations == 0 ? "PASS" : "FAIL");
    std::printf("  headroom     : %.2fm (ceiling %.1fm - eye %.2fm)  [%s]\n",
                headroom, level.ceilingHeight, EYE_HEIGHT, headroom > 0.5f ? "PASS" : "FAIL");
    std::printf("  max rise/step: %.4fm (ramp smoothness)\n", maxStepRise);
    std::printf("  corridors>=6 : %s | branch>=1 : %s\n",
                stats.links >= 6 ? "PASS" : "FAIL",
                stats.junctions >= 1 ? "PASS" : "FAIL");

    const bool ok = (reachedCount == stats.openCells) && (wallViolations == 0) &&
                    (groundViolations == 0) && (headroom > 0.5f) &&
                    (stats.links >= 6) && (stats.junctions >= 1);
    std::printf("  overall      : %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

// ---------------------------------------------------------------- 入口
int main(int argc, char** argv)
{
    std::string shotPath;
    unsigned seed = static_cast<unsigned>(std::time(nullptr));
    float spawnX = NAN;
    float spawnZ = NAN;
    float startYaw = NAN;
    float startPitch = NAN;
    bool wantMap = false;
    bool wantSelfTest = false;
    bool wantSpots = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--map")
            wantMap = true;
        else if (arg == "--selftest")
            wantSelfTest = true;
        else if (arg == "--spots")
            wantSpots = true;
        else if (arg == "--shot" && i + 1 < argc)
            shotPath = argv[++i];
        else if (arg == "--seed" && i + 1 < argc)
            seed = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
        else if (arg == "--pos" && i + 1 < argc)
        {
            float x = 0.0f;
            float z = 0.0f;
            if (std::sscanf(argv[++i], "%f,%f", &x, &z) == 2)
            {
                spawnX = x;
                spawnZ = z;
            }
        }
        else if (arg == "--yaw" && i + 1 < argc)
            startYaw = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--pitch" && i + 1 < argc)
            startPitch = static_cast<float>(std::atof(argv[++i]));
    }

    // 纯文本地图模式:不初始化窗口,用于快速验证布局与连通性
    if (wantMap)
    {
        LevelStats mapStats;
        Level mapLevel = GenerateLevel(seed, mapStats, true);
        PrintMap(mapLevel);
        return 0;
    }

    if (wantSelfTest)
        return RunSelfTest(seed);

    if (wantSpots)
    {
        LevelStats spotStats;
        Level spotLevel = GenerateLevel(seed, spotStats, false);
        PrintTourSpots(spotLevel);
        return 0;
    }

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Backrooms", nullptr, nullptr);
    if (window == nullptr)
    {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);

    if (shotPath.empty())
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    const std::string vertPath = ResolveResource("shaders/basic.vert");
    const std::string fragPath = ResolveResource("shaders/basic.frag");
    Shader shader(vertPath.c_str(), fragPath.c_str());
    if (!shader.valid)
    {
        std::cout << "Shader failed to compile/link, aborting.\n"
                  << "  looked for: " << vertPath << "\n"
                  << "              " << fragPath << std::endl;
        glfwTerminate();
        return -1;
    }

    // ---- 生成关卡 ----
    LevelStats stats;
    Level level = GenerateLevel(seed, stats);

    SceneBuilder scene;
    std::vector<glm::vec3> lampPositions;
    BuildLevelGeometry(level, scene, lampPositions);

    struct SceneMesh
    {
        int material;
        Mesh mesh;
    };
    std::vector<SceneMesh> meshes;
    size_t totalTriangles = 0;
    for (auto& group : scene.groups)
    {
        Mesh mesh;
        mesh.Upload(group.second.vertices, group.second.indices);
        totalTriangles += group.second.indices.size() / 3;
        meshes.push_back({ group.first, std::move(mesh) });
    }

    std::printf("Geometry: %zu material groups, %zu triangles, %zu lamps\n",
                meshes.size(), totalTriangles, lampPositions.size());

    // 小地图上的相机标记:一个指向 +X 的三角形,靠 uModel 摆放、按 yaw 旋转
    MeshData markerData;
    {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 white(1.0f);
        markerData.vertices.push_back({ glm::vec3(1.1f, 0.0f, 0.0f), up, white });
        markerData.vertices.push_back({ glm::vec3(-0.7f, 0.0f, 0.7f), up, white });
        markerData.vertices.push_back({ glm::vec3(-0.7f, 0.0f, -0.7f), up, white });
        markerData.indices = { 0, 1, 2 };
    }
    Mesh markerMesh;
    markerMesh.Upload(markerData.vertices, markerData.indices);

    // ---- 雾中剪影:放在出生点正前方那条走廊的尽头,保证一开局就在视野里 ----
    Mesh silhouetteMesh;
    glm::vec3 silhouettePos(0.0f);
    bool hasSilhouette = false;
    {
        const SpawnView spawnView = FindSpawnView(level);

        // 沿走廊方向取一个仍在这条走廊内的位置(留半格余量,别贴着墙)
        const float runDist = static_cast<float>(spawnView.runCells) * level.cellSize;
        const float dist = std::min(runDist - level.cellSize * 0.6f, 26.0f);

        if (dist > 8.0f)
        {
            const glm::vec3 p = spawnView.position + spawnView.forward * dist;
            int si = static_cast<int>(p.x / level.cellSize);
            int sj = static_cast<int>(p.z / level.cellSize);
            si = std::clamp(si, 0, level.width - 1);
            sj = std::clamp(sj, 0, level.height - 1);

            if (level.IsOpen(si, sj))
            {
                const float cx = (static_cast<float>(si) + 0.5f) * level.cellSize;
                const float cz = (static_cast<float>(sj) + 0.5f) * level.cellSize;
                silhouettePos = glm::vec3(cx, level.GroundHeight(cx, cz), cz);

                MeshData body;
                body.AddBox(glm::vec3(0.0f, 1.16f, 0.0f), glm::vec3(0.20f, 0.38f, 0.11f)); // 躯干
                body.AddBox(glm::vec3(0.0f, 1.67f, 0.0f), glm::vec3(0.11f, 0.13f, 0.11f)); // 头
                body.AddBox(glm::vec3(0.0f, 0.48f, 0.0f), glm::vec3(0.17f, 0.40f, 0.11f)); // 腿
                silhouetteMesh.Upload(body.vertices, body.indices);
                hasSilhouette = true;
            }
        }
    }

    if (hasSilhouette)
        std::printf("Silhouette placed at (%.1f, %.1f)\n", silhouettePos.x, silhouettePos.z);

    // ---- 后处理资源 ----
    const std::string postVert = ResolveResource("shaders/post.vert");
    const std::string postFrag = ResolveResource("shaders/post.frag");
    Shader postShader(postVert.c_str(), postFrag.c_str());
    if (!postShader.valid)
    {
        std::cout << "Post shader failed to compile/link, aborting.\n"
                  << "  looked for: " << postVert << "\n"
                  << "              " << postFrag << std::endl;
        glfwTerminate();
        return -1;
    }

    unsigned int emptyVAO = 0;
    glGenVertexArrays(1, &emptyVAO);

    PostTarget postTarget;

    // 后室标志性的黄绿雾:远处走廊逐渐化进雾里
    const glm::vec3 fogColor(0.50f, 0.47f, 0.35f);
    const float fogDensity = 0.060f;

    // ---- 放置相机:默认站在最长直走廊的起点,朝向走廊深处 ----
    const SpawnView view = FindSpawnView(level);
    camera.Position = glm::vec3(std::isnan(spawnX) ? view.position.x : spawnX,
                                view.position.y + EYE_HEIGHT,
                                std::isnan(spawnZ) ? view.position.z : spawnZ);
    camera.Position.y = level.GroundHeight(camera.Position.x, camera.Position.z) + EYE_HEIGHT;

    camera.Yaw = std::isnan(startYaw) ? view.yaw : startYaw;
    if (!std::isnan(startPitch))
        camera.Pitch = startPitch;
    camera.ProcessMouseMovement(0.0f, 0.0f); // 按当前 yaw/pitch 重算方向向量

    // ---- 每帧挑选离相机最近的若干盏灯 ----
    std::vector<int> lightOrder(lampPositions.size());
    std::iota(lightOrder.begin(), lightOrder.end(), 0);

    const glm::vec3 lightColor(1.20f, 1.12f, 0.86f);

    float lastFrame = 0.0f;
    float titleTimer = 0.0f;
    int framesInWindow = 0;
    float fps = 0.0f;

    while (!glfwWindowShouldClose(window))
    {
        const float currentFrame = static_cast<float>(glfwGetTime());
        const float deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        MoveWithCollision(window, level, deltaTime, shotPath.empty());

        int fbWidth = 0;
        int fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        if (fbWidth <= 0 || fbHeight <= 0)
            continue;

        // ---- 呼吸感:FOV 极缓慢起伏,几乎察觉不到但会让人不适 ----
        const float breath = 0.9f * std::sin(currentFrame * 0.85f);
        const float fov = glm::radians(camera.Zoom + breath);

        // ---- 第一遍:渲染到离屏 FBO ----
        postTarget.Resize(fbWidth, fbHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, postTarget.fbo);
        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(0.01f, 0.01f, 0.01f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const glm::mat4 projection = glm::perspective(
            fov,
            static_cast<float>(fbWidth) / static_cast<float>(fbHeight),
            0.1f, 200.0f);
        const glm::mat4 view = camera.GetViewMatrix();

        shader.use();
        shader.setMat4("uModel", glm::mat4(1.0f));
        shader.setMat4("uView", view);
        shader.setMat4("uProj", projection);
        shader.setVec3("uViewPos", camera.Position);
        shader.setVec3("uFogColor", fogColor);
        shader.setFloat("uFogDensity", fogDensity);

        // 按距离排序,只上传最近的 MAX_LIGHTS 盏
        const int activeLights = static_cast<int>(
            std::min<size_t>(MAX_LIGHTS, lampPositions.size()));
        const glm::vec3 eye = camera.Position;
        std::partial_sort(lightOrder.begin(), lightOrder.begin() + activeLights, lightOrder.end(),
                          [&](int a, int b)
                          {
                              const glm::vec3 da = lampPositions[a] - eye;
                              const glm::vec3 db = lampPositions[b] - eye;
                              return glm::dot(da, da) < glm::dot(db, db);
                          });

        shader.setInt("uLightCount", activeLights);
        for (int i = 0; i < activeLights; ++i)
        {
            const int lampIndex = lightOrder[i];
            shader.setVec3("uLightPos[" + std::to_string(i) + "]", lampPositions[lampIndex]);
            // 灯管频闪:每盏灯有自己的相位,偶尔骤暗甚至熄灭
            shader.setVec3("uLightColor[" + std::to_string(i) + "]",
                           lightColor * LampFlicker(lampIndex, currentFrame));
        }

        for (const auto& sm : meshes)
        {
            if (sm.material >= MAT_MAP_FLOOR)
                continue; // 小地图几何单独一遍绘制
            shader.setInt("uMaterial", sm.material);
            sm.mesh.Draw();
        }

        // 雾中剪影:只在远处出现,靠近到 7m 内消失
        if (hasSilhouette)
        {
            const float dist = glm::length(silhouettePos - camera.Position);
            if (dist > 7.0f && dist < 45.0f)
            {
                shader.setMat4("uModel", glm::translate(glm::mat4(1.0f), silhouettePos));
                shader.setInt("uMaterial", MAT_SHADOW);
                silhouetteMesh.Draw();
                shader.setMat4("uModel", glm::mat4(1.0f));
            }
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // ---- 第二遍:后处理(暗角 / 色差 / 胶片颗粒)----
        glDisable(GL_DEPTH_TEST);
        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        postShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, postTarget.color);
        postShader.setInt("uScene", 0);
        postShader.setVec2("uResolution", glm::vec2(static_cast<float>(fbWidth), static_cast<float>(fbHeight)));
        postShader.setFloat("uTime", currentFrame);
        glBindVertexArray(emptyVAO);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);

        // ---------------- 右上角俯视小地图 ----------------
        {
            const int mapSize = std::max(160, std::min(fbWidth, fbHeight) / 3);
            const int margin = 16;
            const int mapX = fbWidth - mapSize - margin;
            const int mapY = fbHeight - mapSize - margin;

            glEnable(GL_SCISSOR_TEST);

            // 外框
            const int border = 2;
            glScissor(mapX - border, mapY - border, mapSize + 2 * border, mapSize + 2 * border);
            glClearColor(0.62f, 0.59f, 0.42f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);

            // 地图区域
            glScissor(mapX, mapY, mapSize, mapSize);
            glViewport(mapX, mapY, mapSize, mapSize);
            glClearColor(0.09f, 0.09f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            // 整张关卡固定显示,避免相机靠近边界时地图出现大片空洞
            const float mapHalf = level.width * level.cellSize * 0.5f;
            // 俯视相机在 y=20,正交范围要把它整段包住,否则平面几何会被裁掉
            const glm::mat4 mapProj = glm::ortho(-mapHalf, mapHalf, -mapHalf, mapHalf,
                                                 -100.0f, 100.0f);
            const float mapCenterX = mapHalf;
            const float mapCenterZ = mapHalf;
            const glm::mat4 mapView = glm::lookAt(
                glm::vec3(mapCenterX, 20.0f, mapCenterZ),
                glm::vec3(mapCenterX, 0.0f, mapCenterZ),
                glm::vec3(0.0f, 0.0f, -1.0f));

            // 后处理之后要切回场景着色器,否则小地图的 uniform 会设到后处理程序上
            shader.use();
            shader.setMat4("uProj", mapProj);
            shader.setMat4("uView", mapView);
            shader.setMat4("uModel", glm::mat4(1.0f));
            shader.setInt("uLightCount", 0);
            shader.setFloat("uFogDensity", 0.0f);

            for (const auto& sm : meshes)
            {
                if (sm.material < MAT_MAP_FLOOR || sm.material > MAT_MAP_WALL)
                    continue;
                shader.setInt("uMaterial", sm.material);
                sm.mesh.Draw();
            }

            // 相机位置 + 朝向(整图视野下放大一些才看得清)
            glm::mat4 markerModel = glm::translate(
                glm::mat4(1.0f), glm::vec3(camera.Position.x, 0.05f, camera.Position.z));
            markerModel = glm::rotate(markerModel, glm::radians(-camera.Yaw),
                                      glm::vec3(0.0f, 1.0f, 0.0f));
            markerModel = glm::scale(markerModel, glm::vec3(2.8f, 1.0f, 2.8f));
            shader.setMat4("uModel", markerModel);
            shader.setInt("uMaterial", MAT_MAP_MARKER);
            markerMesh.Draw();

            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, fbWidth, fbHeight);
        }

        if (!shotPath.empty())
        {
            std::vector<unsigned char> pixels(static_cast<size_t>(fbWidth) * fbHeight * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, fbWidth, fbHeight, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());

            if (SaveBMP(shotPath, fbWidth, fbHeight, pixels))
                std::cout << "Screenshot saved: " << shotPath << " ("
                          << fbWidth << "x" << fbHeight << ")" << std::endl;

            glfwSetWindowShouldClose(window, true);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();

        ++framesInWindow;
        titleTimer += deltaTime;
        if (titleTimer >= 0.25f)
        {
            fps = static_cast<float>(framesInWindow) / titleTimer;
            framesInWindow = 0;
            titleTimer = 0.0f;

            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "Backrooms | FPS %.0f | Pos (%.2f, %.2f, %.2f) | Seed %u",
                          fps, camera.Position.x, camera.Position.y, camera.Position.z, seed);
            glfwSetWindowTitle(window, buf);
        }
    }

    meshes.clear();
    glfwTerminate();
    return 0;
}
