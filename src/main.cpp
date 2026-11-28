#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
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

static const int MAX_LIGHTS = 8;

// 材质编号必须与 shaders/common/materials.glsl 中的常量一致
enum Material
{
    MAT_FLOOR = 0,
    MAT_WALL = 1,
    MAT_CEILING = 2,
    MAT_PILLAR = 3,
    MAT_LAMP = 4
};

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
    float yoffset = lastY - static_cast<float>(ypos);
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

    // 阶段 1~2 只是骨架:先把相机钉在眼高,真正的碰撞与坡道在阶段 3 做
    camera.Position.y = EYE_HEIGHT;
}

// ---------------------------------------------------------------- 几何构建
struct MeshData
{
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    void AddQuad(const glm::vec3& a, const glm::vec3& b,
                 const glm::vec3& c, const glm::vec3& d,
                 const glm::vec3& normal)
    {
        const unsigned int base = static_cast<unsigned int>(vertices.size());
        const glm::vec3 white(1.0f);
        vertices.push_back({ a, normal, white });
        vertices.push_back({ b, normal, white });
        vertices.push_back({ c, normal, white });
        vertices.push_back({ d, normal, white });
        indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }

    void AddBox(const glm::vec3& center, const glm::vec3& halfSize)
    {
        const glm::vec3& c = center;
        const glm::vec3& h = halfSize;

        AddQuad(c + glm::vec3(-h.x, -h.y, h.z), c + glm::vec3(h.x, -h.y, h.z),
                c + glm::vec3(h.x, h.y, h.z), c + glm::vec3(-h.x, h.y, h.z), glm::vec3(0, 0, 1));
        AddQuad(c + glm::vec3(h.x, -h.y, -h.z), c + glm::vec3(-h.x, -h.y, -h.z),
                c + glm::vec3(-h.x, h.y, -h.z), c + glm::vec3(h.x, h.y, -h.z), glm::vec3(0, 0, -1));
        AddQuad(c + glm::vec3(h.x, -h.y, h.z), c + glm::vec3(h.x, -h.y, -h.z),
                c + glm::vec3(h.x, h.y, -h.z), c + glm::vec3(h.x, h.y, h.z), glm::vec3(1, 0, 0));
        AddQuad(c + glm::vec3(-h.x, -h.y, -h.z), c + glm::vec3(-h.x, -h.y, h.z),
                c + glm::vec3(-h.x, h.y, h.z), c + glm::vec3(-h.x, h.y, -h.z), glm::vec3(-1, 0, 0));
        AddQuad(c + glm::vec3(-h.x, h.y, h.z), c + glm::vec3(h.x, h.y, h.z),
                c + glm::vec3(h.x, h.y, -h.z), c + glm::vec3(-h.x, h.y, -h.z), glm::vec3(0, 1, 0));
        AddQuad(c + glm::vec3(-h.x, -h.y, -h.z), c + glm::vec3(h.x, -h.y, -h.z),
                c + glm::vec3(h.x, -h.y, h.z), c + glm::vec3(-h.x, -h.y, h.z), glm::vec3(0, -1, 0));
    }
};

// 按材质分组,渲染时每种材质一次 draw call
struct SceneBuilder
{
    std::map<int, MeshData> groups;

    void Quad(int material, const glm::vec3& a, const glm::vec3& b,
              const glm::vec3& c, const glm::vec3& d, const glm::vec3& n)
    {
        groups[material].AddQuad(a, b, c, d, n);
    }

    void Box(int material, const glm::vec3& center, const glm::vec3& half)
    {
        groups[material].AddBox(center, half);
    }
};

// 阶段 2 用的测试大厅:只用来看材质效果
static void BuildTestHall(SceneBuilder& scene)
{
    // 地面
    for (int x = -20; x < 20; ++x)
    {
        for (int z = -20; z < 20; ++z)
        {
            scene.Quad(MAT_FLOOR,
                       glm::vec3(x, 0, z), glm::vec3(x + 1, 0, z),
                       glm::vec3(x + 1, 0, z + 1), glm::vec3(x, 0, z + 1),
                       glm::vec3(0, 1, 0));
        }
    }

    // 天花板
    scene.Quad(MAT_CEILING,
               glm::vec3(-ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
               glm::vec3(ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
               glm::vec3(ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
               glm::vec3(-ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
               glm::vec3(0, -1, 0));

    // 四面墙(法线朝内)
    scene.Quad(MAT_WALL, glm::vec3(-ROOM_HALF, 0, ROOM_HALF), glm::vec3(ROOM_HALF, 0, ROOM_HALF),
               glm::vec3(ROOM_HALF, ROOM_HEIGHT, ROOM_HALF), glm::vec3(-ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
               glm::vec3(0, 0, -1));
    scene.Quad(MAT_WALL, glm::vec3(ROOM_HALF, 0, -ROOM_HALF), glm::vec3(-ROOM_HALF, 0, -ROOM_HALF),
               glm::vec3(-ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF), glm::vec3(ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
               glm::vec3(0, 0, 1));
    scene.Quad(MAT_WALL, glm::vec3(ROOM_HALF, 0, ROOM_HALF), glm::vec3(ROOM_HALF, 0, -ROOM_HALF),
               glm::vec3(ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF), glm::vec3(ROOM_HALF, ROOM_HEIGHT, ROOM_HALF),
               glm::vec3(-1, 0, 0));
    scene.Quad(MAT_WALL, glm::vec3(-ROOM_HALF, 0, -ROOM_HALF), glm::vec3(-ROOM_HALF, 0, ROOM_HALF),
               glm::vec3(-ROOM_HALF, ROOM_HEIGHT, ROOM_HALF), glm::vec3(-ROOM_HALF, ROOM_HEIGHT, -ROOM_HALF),
               glm::vec3(1, 0, 0));

    // 柱子
    for (int i = -1; i <= 1; i += 2)
    {
        for (int j = -1; j <= 1; j += 2)
        {
            scene.Box(MAT_PILLAR, glm::vec3(9.0f * i, ROOM_HEIGHT * 0.5f, 9.0f * j),
                      glm::vec3(0.5f, ROOM_HEIGHT * 0.5f, 0.5f));
        }
    }

    // 天花板灯管(位置与光源对应)
    const float lampY = ROOM_HEIGHT - 0.05f;
    for (int k = -6; k <= 6; k += 6)
    {
        scene.Quad(MAT_LAMP,
                   glm::vec3(k - 0.15f, lampY, 2.4f), glm::vec3(k + 0.15f, lampY, 2.4f),
                   glm::vec3(k + 0.15f, lampY, -2.4f), glm::vec3(k - 0.15f, lampY, -2.4f),
                   glm::vec3(0, -1, 0));
    }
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

    SceneBuilder scene;
    BuildTestHall(scene);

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

    std::cout << "Scene ready: " << meshes.size() << " material groups, "
              << totalTriangles << " triangles" << std::endl;

    // 光源:与天花板灯管位置一一对应
    glm::vec3 lightPositions[MAX_LIGHTS] = {
        glm::vec3(-6.0f, ROOM_HEIGHT - 0.25f, 0.0f),
        glm::vec3(0.0f, ROOM_HEIGHT - 0.25f, 0.0f),
        glm::vec3(6.0f, ROOM_HEIGHT - 0.25f, 0.0f),
        glm::vec3(0.0f, ROOM_HEIGHT - 0.25f, -13.0f),
    };
    glm::vec3 lightColors[MAX_LIGHTS] = {
        glm::vec3(1.15f, 1.07f, 0.84f),
        glm::vec3(1.15f, 1.07f, 0.84f),
        glm::vec3(1.15f, 1.07f, 0.84f),
        glm::vec3(0.80f, 0.72f, 0.52f),
    };
    int lightCount = 4;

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

        glClearColor(0.02f, 0.02f, 0.02f, 1.0f);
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

        shader.setInt("uLightCount", lightCount);
        for (int i = 0; i < lightCount; ++i)
        {
            shader.setVec3("uLightPos[" + std::to_string(i) + "]", lightPositions[i]);
            shader.setVec3("uLightColor[" + std::to_string(i) + "]", lightColors[i]);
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
                          "Backrooms | FPS %.0f | Pos (%.2f, %.2f, %.2f)",
                          fps, camera.Position.x, camera.Position.y, camera.Position.z);
            glfwSetWindowTitle(window, buf);
        }
    }

    meshes.clear();
    glfwTerminate();
    return 0;
}
