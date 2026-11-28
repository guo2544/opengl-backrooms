#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "Camera.h"
#include "Mesh.h"
#include "Shader.h"

// ---------------------------------------------------------------- 常量
static const unsigned int SCR_WIDTH = 1280;
static const unsigned int SCR_HEIGHT = 720;

static const float ROOM_HALF = 20.0f;   // 测试大厅半边长
static const float ROOM_HEIGHT = 3.2f;  // 层高
static const float EYE_HEIGHT = 1.65f;  // 眼高

// ---------------------------------------------------------------- 全局状态
static Camera camera(glm::vec3(0.0f, EYE_HEIGHT, 12.0f));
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

    float xoffset = static_cast<float>(xpos) - lastX;
    float yoffset = lastY - static_cast<float>(ypos); // 屏幕 Y 向下,需要翻转
    lastX = static_cast<float>(xpos);
    lastY = static_cast<float>(ypos);

    camera.ProcessMouseMovement(xoffset, yoffset);
}

static void processInput(GLFWwindow* window, float deltaTime)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    float sprint = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ? 2.0f : 1.0f;
    camera.MovementSpeed = 3.0f * sprint;

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        camera.ProcessKeyboard(FORWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        camera.ProcessKeyboard(BACKWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        camera.ProcessKeyboard(LEFT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        camera.ProcessKeyboard(RIGHT, deltaTime);

    // 阶段 1 只是骨架:先把相机钉在眼高,真正的碰撞在阶段 3 做
    camera.Position.y = EYE_HEIGHT;
}

// ---------------------------------------------------------------- 几何构建
struct MeshData
{
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    void AddQuad(const glm::vec3& a, const glm::vec3& b,
                 const glm::vec3& c, const glm::vec3& d,
                 const glm::vec3& normal, const glm::vec3& color)
    {
        const unsigned int base = static_cast<unsigned int>(vertices.size());
        vertices.push_back({ a, normal, color });
        vertices.push_back({ b, normal, color });
        vertices.push_back({ c, normal, color });
        vertices.push_back({ d, normal, color });
        indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }

    // 轴对齐盒子(用于柱子等)
    void AddBox(const glm::vec3& center, const glm::vec3& halfSize, const glm::vec3& color)
    {
        const glm::vec3& c = center;
        const glm::vec3& h = halfSize;

        // 前面 +Z
        AddQuad(c + glm::vec3(-h.x, -h.y, h.z), c + glm::vec3(h.x, -h.y, h.z),
                c + glm::vec3(h.x, h.y, h.z), c + glm::vec3(-h.x, h.y, h.z),
                glm::vec3(0, 0, 1), color);
        // 后面 -Z
        AddQuad(c + glm::vec3(h.x, -h.y, -h.z), c + glm::vec3(-h.x, -h.y, -h.z),
                c + glm::vec3(-h.x, h.y, -h.z), c + glm::vec3(h.x, h.y, -h.z),
                glm::vec3(0, 0, -1), color);
        // 右面 +X
        AddQuad(c + glm::vec3(h.x, -h.y, h.z), c + glm::vec3(h.x, -h.y, -h.z),
                c + glm::vec3(h.x, h.y, -h.z), c + glm::vec3(h.x, h.y, h.z),
                glm::vec3(1, 0, 0), color);
        // 左面 -X
        AddQuad(c + glm::vec3(-h.x, -h.y, -h.z), c + glm::vec3(-h.x, -h.y, h.z),
                c + glm::vec3(-h.x, h.y, h.z), c + glm::vec3(-h.x, h.y, -h.z),
                glm::vec3(-1, 0, 0), color);
        // 顶面 +Y
        AddQuad(c + glm::vec3(-h.x, h.y, h.z), c + glm::vec3(h.x, h.y, h.z),
                c + glm::vec3(h.x, h.y, -h.z), c + glm::vec3(-h.x, h.y, -h.z),
                glm::vec3(0, 1, 0), color);
        // 底面 -Y
        AddQuad(c + glm::vec3(-h.x, -h.y, -h.z), c + glm::vec3(h.x, -h.y, -h.z),
                c + glm::vec3(h.x, -h.y, h.z), c + glm::vec3(-h.x, -h.y, h.z),
                glm::vec3(0, -1, 0), color);
    }
};

// 搭一个阶段 1 用的测试大厅:棋盘地面 + 四面墙 + 天花板 + 柱子 + 灯管
static MeshData BuildTestHall()
{
    MeshData m;

    const glm::vec3 floorA(0.34f, 0.31f, 0.24f);
    const glm::vec3 floorB(0.28f, 0.26f, 0.20f);
    const glm::vec3 wallCol(0.62f, 0.58f, 0.42f);
    const glm::vec3 ceilCol(0.56f, 0.55f, 0.47f);
    const glm::vec3 pillarCol(0.50f, 0.48f, 0.38f);
    const glm::vec3 lampCol(2.4f, 2.2f, 1.6f);

    // 地面:每格 1m,交替明暗,方便看出移动
    for (int x = -20; x < 20; ++x)
    {
        for (int z = -20; z < 20; ++z)
        {
            const glm::vec3 col = ((x + z) & 1) ? floorA : floorB;
            m.AddQuad(glm::vec3(x, 0, z), glm::vec3(x + 1, 0, z),
                      glm::vec3(x + 1, 0, z + 1), glm::vec3(x, 0, z + 1),
                      glm::vec3(0, 1, 0), col);
        }
    }

    // 天花板
    m.AddQuad(glm::vec3(-ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
              glm::vec3(ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
              glm::vec3(ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
              glm::vec3(-ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
              glm::vec3(0, -1, 0), ceilCol);

    // 四面墙(法线朝内)
    m.AddQuad(glm::vec3(-ROOM_HALF, 0, ROOM_HALF), glm::vec3(ROOM_HALF, 0, ROOM_HALF),
              glm::vec3(ROOM_HALF, ROOM_HEIGHT, ROOM_HALF), glm::vec3(-ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
              glm::vec3(0, 0, -1), wallCol);

    m.AddQuad(glm::vec3(ROOM_HALF, 0, -ROOM_HALF), glm::vec3(-ROOM_HALF, 0, -ROOM_HALF),
              glm::vec3(-ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF), glm::vec3(ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
              glm::vec3(0, 0, 1), wallCol);

    m.AddQuad(glm::vec3(ROOM_HALF, 0, ROOM_HALF), glm::vec3(ROOM_HALF, 0, -ROOM_HALF),
              glm::vec3(ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF), glm::vec3(ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
              glm::vec3(-1, 0, 0), wallCol);

    m.AddQuad(glm::vec3(-ROOM_HALF, 0, -ROOM_HALF), glm::vec3(-ROOM_HALF, 0, ROOM_HALF),
              glm::vec3(-ROOM_HALF, ROOM_HEIGHT, ROOM_HALF), glm::vec3(-ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
              glm::vec3(1, 0, 0), wallCol);

    // 柱子
    for (int i = -1; i <= 1; i += 2)
    {
        for (int j = -1; j <= 1; j += 2)
        {
            m.AddBox(glm::vec3(9.0f * i, ROOM_HEIGHT * 0.5f, 9.0f * j),
                     glm::vec3(0.5f, ROOM_HEIGHT * 0.5f, 0.5f), pillarCol);
        }
    }

    // 天花板上的灯管(阶段 3 会把它们变成真正的光源位置)
    const float lampY = ROOM_HEIGHT - 0.05f;
    for (int k = -6; k <= 6; k += 6)
    {
        m.AddQuad(glm::vec3(k - 0.15f, lampY, 2.4f), glm::vec3(k + 0.15f, lampY, 2.4f),
                  glm::vec3(k + 0.15f, lampY, -2.4f), glm::vec3(k - 0.15f, lampY, -2.4f),
                  glm::vec3(0, -1, 0), lampCol);
    }

    return m;
}

// ---------------------------------------------------------------- 截图
// 把 glReadPixels 拿到的 BGR(自下而上)写成 24 位 BMP,再用外部工具转 PNG 即可。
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

// ---------------------------------------------------------------- 入口
int main(int argc, char** argv)
{
    std::string shotPath;
    for (int i = 1; i < argc; ++i)
    {
        if (std::string(argv[i]) == "--shot" && i + 1 < argc)
            shotPath = argv[i + 1];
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

    // 捕获鼠标(截图模式下不抢鼠标)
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

    MeshData hall = BuildTestHall();
    Mesh mesh;
    mesh.Upload(hall.vertices, hall.indices);

    std::cout << "Scene ready: " << hall.vertices.size() << " vertices, "
              << hall.indices.size() / 3 << " triangles" << std::endl;

    glm::vec3 lightPos(0.0f, ROOM_HEIGHT - 0.3f, 0.0f);
    glm::vec3 lightColor(1.0f, 0.97f, 0.85f);

    float lastFrame = 0.0f;
    float titleTimer = 0.0f;
    int framesInWindow = 0;
    float fps = 0.0f;

    while (!glfwWindowShouldClose(window))
    {
        const float currentFrame = static_cast<float>(glfwGetTime());
        const float deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window, deltaTime);

        glClearColor(0.03f, 0.03f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom),
                                                static_cast<float>(SCR_WIDTH) / static_cast<float>(SCR_HEIGHT),
                                                0.1f, 200.0f);
        glm::mat4 view = camera.GetViewMatrix();

        shader.use();
        shader.setMat4("uModel", glm::mat4(1.0f));
        shader.setMat4("uView", view);
        shader.setMat4("uProj", projection);
        shader.setVec3("uViewPos", camera.Position);
        shader.setVec3("uLightPos", lightPos);
        shader.setVec3("uLightColor", lightColor);
        mesh.Draw();

        // 截图模式:画完一帧就保存并退出(不依赖显示器是否亮着)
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

        // 标题栏:FPS + 相机坐标(每 0.25s 刷新一次)
        ++framesInWindow;
        titleTimer += deltaTime;
        if (titleTimer >= 0.25f)
        {
            fps = static_cast<float>(framesInWindow) / titleTimer;
            framesInWindow = 0;
            titleTimer = 0.0f;

            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "Backrooms | FPS %.0f | Pos (%.2f, %.2f, %.2f) | Yaw %.1f Pitch %.1f",
                          fps, camera.Position.x, camera.Position.y, camera.Position.z,
                          camera.Yaw, camera.Pitch);
            glfwSetWindowTitle(window, buf);
        }
    }

    mesh.Destroy();
    glfwTerminate();
    return 0;
}
