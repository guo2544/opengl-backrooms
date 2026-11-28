#ifndef GEOMETRY_H
#define GEOMETRY_H

#include <glm/glm.hpp>

#include <map>
#include <vector>

#include "Mesh.h"

// CPU 侧的三角形数据。所有几何都由代码在运行时生成,不读取任何模型文件。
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

// 按材质分组收集几何,渲染时每种材质一次 draw call。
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

#endif
