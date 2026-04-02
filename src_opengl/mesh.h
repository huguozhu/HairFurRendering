#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 texCoord;
};

class SphereMesh {
public:
    unsigned int VAO, VBO, EBO;
    unsigned int indexCount;

    SphereMesh(float radius = 1.0f, int sectors = 64, int stacks = 32) {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;

        for (int i = 0; i <= stacks; ++i) {
            float stackAngle = (float)M_PI / 2.0f - (float)i * (float)M_PI / stacks;
            float xy = radius * cosf(stackAngle);
            float z = radius * sinf(stackAngle);

            for (int j = 0; j <= sectors; ++j) {
                float sectorAngle = 2.0f * (float)M_PI * j / sectors;

                Vertex v;
                v.position = glm::vec3(xy * cosf(sectorAngle), z, xy * sinf(sectorAngle));
                v.normal = glm::normalize(v.position);
                v.texCoord = glm::vec2((float)j / sectors, (float)i / stacks);
                vertices.push_back(v);
            }
        }

        for (int i = 0; i < stacks; ++i) {
            for (int j = 0; j < sectors; ++j) {
                int first = i * (sectors + 1) + j;
                int second = first + sectors + 1;

                indices.push_back(first);
                indices.push_back(second);
                indices.push_back(first + 1);

                indices.push_back(first + 1);
                indices.push_back(second);
                indices.push_back(second + 1);
            }
        }

        indexCount = (unsigned int)indices.size();

        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glGenBuffers(1, &EBO);

        glBindVertexArray(VAO);

        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, texCoord));
        glEnableVertexAttribArray(2);

        glBindVertexArray(0);
    }

    void draw() const {
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
    }

    ~SphereMesh() {
        glDeleteVertexArrays(1, &VAO);
        glDeleteBuffers(1, &VBO);
        glDeleteBuffers(1, &EBO);
    }
};

// ============================================================
// Huawei Hanhan cartoon head mesh
// ============================================================
class HanhanHeadMesh {
public:
    unsigned int VAO = 0, VBO = 0, EBO = 0;
    unsigned int indexCount = 0;

    // Head ellipsoid scale
    static constexpr float SX = 1.0f;
    static constexpr float SY = 1.05f;
    static constexpr float SZ = 0.95f;

    HanhanHeadMesh(float radius = 1.0f, int sectors = 64, int stacks = 32) {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;

        // --- Main head (ellipsoid, no ears) ---
        generateEllipsoid(vertices, indices,
                          glm::vec3(0.0f), glm::vec3(radius * SX, radius * SY, radius * SZ),
                          sectors, stacks);

        indexCount = (unsigned int)indices.size();

        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glGenBuffers(1, &EBO);

        glBindVertexArray(VAO);

        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, texCoord));
        glEnableVertexAttribArray(2);

        glBindVertexArray(0);
    }

    void draw() const {
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
    }

    // Check if a world-space point is in the face feature region (eyes + mouth only)
    static bool isFaceRegion(glm::vec3 pos) {
        if (pos.z < 0.4f) return false; // must be front-facing

        float x = pos.x, y = pos.y;

        // Left eye region
        float dxL = x + 0.24f, dyL = y - 0.18f;
        if (dxL * dxL + dyL * dyL < 0.20f * 0.20f) return true;

        // Right eye region
        float dxR = x - 0.24f, dyR = y - 0.18f;
        if (dxR * dxR + dyR * dyR < 0.20f * 0.20f) return true;

        // Nose + mouth region
        float dxM = x, dyM = y + 0.05f;
        if (dxM * dxM / (0.15f * 0.15f) + dyM * dyM / (0.18f * 0.18f) < 1.0f) return true;

        return false;
    }

    // Check if a point is on an ear (for hair generation)
    static bool isEarRegion(glm::vec3 pos, float radius = 1.0f) {
        glm::vec3 earL(-0.5f * radius, 0.85f * radius, 0.0f);
        glm::vec3 earR(0.5f * radius, 0.85f * radius, 0.0f);
        glm::vec3 earScale(0.25f * radius, 0.35f * radius, 0.22f * radius);

        auto inEar = [&](glm::vec3 center) {
            glm::vec3 d = pos - center;
            return (d.x * d.x) / (earScale.x * earScale.x) +
                   (d.y * d.y) / (earScale.y * earScale.y) +
                   (d.z * d.z) / (earScale.z * earScale.z) < 1.5f;
        };
        return inEar(earL) || inEar(earR);
    }

    ~HanhanHeadMesh() {
        if (VAO) glDeleteVertexArrays(1, &VAO);
        if (VBO) glDeleteBuffers(1, &VBO);
        if (EBO) glDeleteBuffers(1, &EBO);
    }

private:
    static void generateEllipsoid(std::vector<Vertex>& vertices,
                                   std::vector<unsigned int>& indices,
                                   glm::vec3 center, glm::vec3 scale,
                                   int sectors, int stacks) {
        unsigned int baseIdx = (unsigned int)vertices.size();

        for (int i = 0; i <= stacks; ++i) {
            float stackAngle = (float)M_PI / 2.0f - (float)i * (float)M_PI / stacks;
            float cosStack = cosf(stackAngle);
            float sinStack = sinf(stackAngle);

            for (int j = 0; j <= sectors; ++j) {
                float sectorAngle = 2.0f * (float)M_PI * j / sectors;

                // Unit sphere position
                float ux = cosStack * cosf(sectorAngle);
                float uy = sinStack;
                float uz = cosStack * sinf(sectorAngle);

                Vertex v;
                v.position = center + glm::vec3(ux * scale.x, uy * scale.y, uz * scale.z);

                // Normal for ellipsoid: gradient of (x/sx)^2 + (y/sy)^2 + (z/sz)^2 = 1
                v.normal = glm::normalize(glm::vec3(
                    ux / scale.x, uy / scale.y, uz / scale.z
                ));

                v.texCoord = glm::vec2((float)j / sectors, (float)i / stacks);
                vertices.push_back(v);
            }
        }

        for (int i = 0; i < stacks; ++i) {
            for (int j = 0; j < sectors; ++j) {
                unsigned int first = baseIdx + i * (sectors + 1) + j;
                unsigned int second = first + sectors + 1;

                indices.push_back(first);
                indices.push_back(second);
                indices.push_back(first + 1);

                indices.push_back(first + 1);
                indices.push_back(second);
                indices.push_back(second + 1);
            }
        }
    }
};
