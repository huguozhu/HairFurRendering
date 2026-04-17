#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <vector>
#include <random>
#include <cmath>
#include "mesh.h"

// Each strand has NUM_CONTROL_POINTS control points for Catmull-Rom interpolation.
// The compute shader will tessellate between them.
static const int NUM_CONTROL_POINTS = 15;

struct StrandControlPoint {
    glm::vec4 position; // xyz = position, w = thickness
};

struct StrandData {
    StrandControlPoint points[NUM_CONTROL_POINTS];
};

class HairGenerator {
public:
    unsigned int strandSSBO = 0;
    unsigned int vertexSSBO = 0;
    unsigned int hairEBO = 0;
    unsigned int hairVAO = 0;
    unsigned int indexCount = 0;

    int numStrands = 0;
    int segmentsPerStrand = 8;   // tessellation segments per spline section
    int vertsPerStrand = 0;      // total vertices per strand after tessellation

    void generate(float sphereRadius, int strandCount, float hairLength, unsigned int seed = 42,
                  float thickness = 0.008f, float gravity = 0.6f, float dirJitterScale = 3.0f,
                  float weight = 1.0f, float wanderStrength = 0.03f) {
        numStrands = strandCount;
        // Each pair of adjacent control points yields segmentsPerStrand sub-segments
        // Total segments = (NUM_CONTROL_POINTS - 3) * segmentsPerStrand (Catmull-Rom needs 4 points per segment)
        // For 6 control points: 3 spline sections * segmentsPerStrand segments
        int splineSections = NUM_CONTROL_POINTS - 3;
        int totalSegments = splineSections * segmentsPerStrand;
        vertsPerStrand = (totalSegments + 1) * 2; // triangle strip: 2 verts per cross-section

        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> distAngle(0.0f, 2.0f * glm::pi<float>());
        std::uniform_real_distribution<float> distCos(-1.0f, 1.0f);
        std::uniform_real_distribution<float> distJitter(-0.008f, 0.008f);     // very subtle jitter for smooth strands
        std::uniform_real_distribution<float> distLength(0.7f, 1.0f);        // random 0.7~1.0x of base length
        std::uniform_real_distribution<float> distCurl(-0.012f, 0.012f);     // gentle curl for silky look
        std::uniform_real_distribution<float> distThickness(0.6f, 1.3f);     // moderate thickness range
        std::uniform_real_distribution<float> distRootOffset(-0.03f, 0.03f); // random root displacement
        std::uniform_real_distribution<float> distColorRand(0.0f, 1.0f);     // per-strand color seed

        std::vector<StrandData> strands(numStrands);

        // Head ellipsoid scales
        glm::vec3 headScale(sphereRadius * HanhanHeadMesh::SX,
                            sphereRadius * HanhanHeadMesh::SY,
                            sphereRadius * HanhanHeadMesh::SZ);

        for (int i = 0; i < numStrands; ++i) {
            // Sample random point on ellipsoid surface, skip face region
            glm::vec3 rootPos, normal;
            int attempts = 0;
            do {
                float phi = distAngle(rng);
                float cosTheta = distCos(rng);
                float sinTheta = std::sqrt(1.0f - cosTheta * cosTheta);

                // Unit sphere point, then scale to ellipsoid
                glm::vec3 unitPos(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
                rootPos = unitPos * headScale;

                // Ellipsoid normal = gradient
                normal = glm::normalize(glm::vec3(
                    unitPos.x / headScale.x,
                    unitPos.y / headScale.y,
                    unitPos.z / headScale.z
                ));

                rootPos += glm::vec3(distRootOffset(rng), distRootOffset(rng), distRootOffset(rng));
                attempts++;
            } while (HanhanHeadMesh::isFaceRegion(rootPos) && attempts < 100);

            if (attempts >= 100) continue; // safety: skip if stuck

            // Region: h01 = 0(bottom) ~ 1(top), smooth S-curve
            float h01 = glm::clamp(rootPos.y / headScale.y * 0.5f + 0.5f, 0.0f, 1.0f);
            float hSmooth = glm::smoothstep(0.0f, 1.0f, h01);

            // Region-based direction jitter: top more spread, bottom tight
            float regionJitter = glm::mix(0.3f, 1.6f, hSmooth);
            glm::vec3 dirJitter(distRootOffset(rng) * dirJitterScale * regionJitter,
                                distRootOffset(rng) * dirJitterScale * regionJitter,
                                distRootOffset(rng) * dirJitterScale * regionJitter);
            // Top: upward bias for crown effect
            float upBias = glm::mix(-0.1f, 0.6f, hSmooth);
            glm::vec3 growDir = glm::normalize(normal + dirJitter + glm::vec3(0.0f, upBias, 0.0f));

            // Region-based length: bottom very short, top long
            float regionLengthMul = glm::mix(0.08f, 1.4f, hSmooth);
            float strandLength = hairLength * distLength(rng) * regionLengthMul;

            // Gravity with weight: longer strands are heavier, droop more
            float regionGravity = gravity * glm::mix(0.8f, 0.2f, hSmooth);
            // Per-strand weight: random 0.6~1.4 × global weight × length-proportional
            float strandWeight = weight * (0.6f + distLength(rng) * 0.8f) * regionLengthMul;
            regionGravity *= strandWeight;

            float thicknessFactor = distThickness(rng);
            float colorSeed = distColorRand(rng); // per-strand color randomness

            // Build a local coordinate frame
            glm::vec3 up = (std::abs(growDir.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            glm::vec3 tangent = glm::normalize(glm::cross(up, growDir));
            glm::vec3 bitangent = glm::cross(growDir, tangent);

            // Per-strand curl parameters
            float curlFreq = 2.0f + distLength(rng) * 3.0f;    // 2~5 cycles along strand
            float curlAmp  = 0.005f + distLength(rng) * 0.015f; // subtle curl amplitude
            float curlPhase = distAngle(rng);                    // random phase offset

            // Per-strand random wander: causes strands to cross each other
            // Each strand gets a unique wander "seed" that drives irregular lateral drift
            float wanderSeedT = distAngle(rng);  // random seed for tangent wander
            float wanderSeedB = distAngle(rng);  // random seed for bitangent wander
            float wanderAmp = wanderStrength + distLength(rng) * wanderStrength; // per-strand variation

            // Generate control points along the strand
            for (int j = 0; j < NUM_CONTROL_POINTS; ++j) {
                float t = (float)j / (float)(NUM_CONTROL_POINTS - 1);

                // Base position along grow direction with gravity
                glm::vec3 pos = rootPos + growDir * (t * strandLength);
                pos.y -= regionGravity * strandLength * t * t;

                // Curl: sinusoidal lateral displacement, grows toward tip
                float curlAmount = t * t * curlAmp * strandLength;
                pos += tangent  * std::sin(t * curlFreq * glm::pi<float>() + curlPhase) * curlAmount;
                pos += bitangent * std::cos(t * curlFreq * glm::pi<float>() + curlPhase) * curlAmount * 0.5f;

                // Random wander: irregular lateral drift that causes strand crossing
                // Multiple frequencies summed (like mini-FBM) for natural irregularity
                float wt = t * strandLength;
                float wanderT = std::sin(wt * 2.1f + wanderSeedT) * 0.5f
                              + std::sin(wt * 5.3f + wanderSeedT * 1.7f) * 0.3f
                              + std::sin(wt * 11.7f + wanderSeedT * 2.3f) * 0.2f;
                float wanderB = std::cos(wt * 1.7f + wanderSeedB) * 0.5f
                              + std::cos(wt * 4.9f + wanderSeedB * 1.3f) * 0.3f
                              + std::cos(wt * 9.3f + wanderSeedB * 2.7f) * 0.2f;
                float wanderGrow = t * t; // grows toward tip
                pos += tangent   * wanderT * wanderAmp * wanderGrow * strandLength;
                pos += bitangent * wanderB * wanderAmp * wanderGrow * strandLength;

                // Non-linear thickness: exponential taper toward tip
                float thick = thickness * thicknessFactor * std::pow(1.0f - t, 1.5f);

                strands[i].points[j].position = glm::vec4(pos, thick);
            }
        }

        // Create strand control point SSBO (binding = 0)
        glGenBuffers(1, &strandSSBO);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, strandSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER,
                     strands.size() * sizeof(StrandData),
                     strands.data(), GL_STATIC_DRAW);

        // Create output vertex SSBO (binding = 1)
        // Each vertex: vec4 position, vec4 normal, vec4 tangent = 48 bytes
        size_t totalVerts = (size_t)numStrands * vertsPerStrand;
        size_t vertexBufferSize = totalVerts * 3 * sizeof(glm::vec4); // 3 vec4s per vertex
        glGenBuffers(1, &vertexSSBO);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, vertexSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER, vertexBufferSize, nullptr, GL_DYNAMIC_DRAW);

        // Build index buffer with primitive restart for single-draw-call rendering
        // Each strand: vertsPerStrand indices + 1 restart index (0xFFFFFFFF)
        std::vector<unsigned int> indices;
        indices.reserve((size_t)numStrands * (vertsPerStrand + 1));
        for (int s = 0; s < numStrands; ++s) {
            unsigned int base = s * vertsPerStrand;
            for (int v = 0; v < vertsPerStrand; ++v)
                indices.push_back(base + v);
            indices.push_back(0xFFFFFFFF); // primitive restart
        }
        indexCount = (unsigned int)indices.size();

        glGenBuffers(1, &hairEBO);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, hairEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int),
                     indices.data(), GL_STATIC_DRAW);

        // Create VAO with vertex SSBO + index buffer
        glGenVertexArrays(1, &hairVAO);
        glBindVertexArray(hairVAO);

        glBindBuffer(GL_ARRAY_BUFFER, vertexSSBO);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, hairEBO);

        // position (vec4)
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 3 * sizeof(glm::vec4), (void*)0);
        glEnableVertexAttribArray(0);
        // normal (vec4): xyz = normal, w = v texcoord (along strand 0~1)
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 3 * sizeof(glm::vec4), (void*)(sizeof(glm::vec4)));
        glEnableVertexAttribArray(1);
        // tangent (vec4): xyz = tangent along strand
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 3 * sizeof(glm::vec4), (void*)(2 * sizeof(glm::vec4)));
        glEnableVertexAttribArray(2);

        glBindVertexArray(0);
    }

    void bindForCompute() const {
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, strandSSBO);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, vertexSSBO);
    }

    void draw() const {
        glEnable(GL_PRIMITIVE_RESTART);
        glPrimitiveRestartIndex(0xFFFFFFFF);
        glBindVertexArray(hairVAO);
        glDrawElements(GL_TRIANGLE_STRIP, indexCount, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        glDisable(GL_PRIMITIVE_RESTART);
    }

    ~HairGenerator() {
        if (strandSSBO) glDeleteBuffers(1, &strandSSBO);
        if (vertexSSBO) glDeleteBuffers(1, &vertexSSBO);
        if (hairEBO) glDeleteBuffers(1, &hairEBO);
        if (hairVAO) glDeleteVertexArrays(1, &hairVAO);
    }
};
