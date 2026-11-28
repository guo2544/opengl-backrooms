#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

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

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--map")
            wantMap = true;
        else if (arg == "--selftest")
            wantSelfTest = true;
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

    Shader shader("shaders/basic.vert", "shaders/basic.frag");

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

        glClearColor(0.01f, 0.01f, 0.01f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const glm::mat4 projection = glm::perspective(
            glm::radians(camera.Zoom),
            static_cast<float>(SCR_WIDTH) / static_cast<float>(SCR_HEIGHT),
            0.1f, 200.0f);
        const glm::mat4 view = camera.GetViewMatrix();

        shader.use();
        shader.setMat4("uModel", glm::mat4(1.0f));
        shader.setMat4("uView", view);
        shader.setMat4("uProj", projection);
        shader.setVec3("uViewPos", camera.Position);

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
            const glm::vec3& lp = lampPositions[lightOrder[i]];
            shader.setVec3("uLightPos[" + std::to_string(i) + "]", lp);
            shader.setVec3("uLightColor[" + std::to_string(i) + "]", lightColor);
        }

        for (const auto& sm : meshes)
        {
            shader.setInt("uMaterial", sm.material);
            sm.mesh.Draw();
        }

        if (!shotPath.empty())
        {
            int fbWidth = 0;
            int fbHeight = 0;
            glfwGetFramebufferSize(window, &fbWidth, &fbHeight);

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
