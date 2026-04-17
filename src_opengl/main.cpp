#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <iostream>
#include <string>
#include <cstdio>

#include "shader.h"
#include "mesh.h"
#include "hair_generator.h"

// Window settings
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 900;

// Camera / mouse state
float cameraDistance = 7.5f;
float rotationX = 10.0f;
float rotationY = 0.0f;
bool leftMousePressed = false;
bool rightMousePressed = false;
double lastMouseX = 0.0, lastMouseY = 0.0;
double curMouseX = 0.0, curMouseY = 0.0;

// Hair interaction (ray-based)
glm::vec3 interactRayOrigin(0.0f);
glm::vec3 interactRayDir(0.0f, 0.0f, -1.0f);
float interactRadius = 0.25f;
float interactStrength = 1.2f;
bool interactActive = false;

// ============================================================
// All tunable parameters (exposed via ImGui)
// ============================================================
struct HairParams {
    int numStrands = 36000;
    float hairLength = 2.0f;
    float longLengthMul = 0.35f;
    float shortLengthMul = 0.08f;
    float thickness = 0.028f;
    float gravity = 0.6f;
    float weight = 1.0f;
    float dirJitterScale = 3.0f;
    float frizzStrength = 0.02f;
    float frizzFrequency = 3.0f;
    float wanderStrength = 0.1f;
    bool needRegenerate = false;
} hairParams;

struct ColorParams {
    float bodyColor[3] = {0.05f, 0.05f, 0.07f};
} colorParams;

// Melanin-based hair color system
struct MelaninParams {
    float melanin = 0.5f;           // 0=blonde, 0.5=brown, 1=black
    float melaninRedness = 0.2f;    // pheomelanin: 0=cool, 1=warm/red
    float melaninRandomize = 0.15f; // per-strand variation
    float randomizeScale = 1.0f;    // randomization frequency
    float randomizeWeight = 1.0f;   // randomization blend
    float darkenWeight = 0.1f;      // darken some strands
    float age = 0.0f;               // gray hair: 0=young, 1=fully gray
    float ageScale = 0.3f;
    float ageWeight = 1.0f;
    float dyeAmount = 0.85f;        // 0=natural, 1=fully dyed
    float dyeColor[3] = {0.1f, 0.15f, 0.85f}; // blue dye
    float dyeRandomize = 0.1f;
} melaninParams;

struct SpecularParams {
    float lightPos[3] = {3.0f, 5.0f, 4.0f};
    float lightColor[3] = {1.0f, 0.95f, 0.9f};
    float roughness = 0.15f;
    float ior = 1.55f;
    float shift = -0.12f;
    float lobe1Tint[3] = {1.0f, 1.0f, 1.0f};    // primary: white
    float lobe2Tint[3] = {0.8f, 0.85f, 1.0f};    // secondary: slightly blue
    float diffuseWeight = 0.3f;
} specularParams;

struct TransmissionParams {
    float weight = 0.4f;
    float tint[3] = {0.8f, 0.6f, 0.3f};  // warm transmission
} transmissionParams;

struct EmissionParams {
    float strength = 0.0f;
    float color[3] = {1.0f, 1.0f, 1.0f};
    float opacity = 0.5f;
} emissionParams;

struct WindParams {
    float windDir[3] = {1.0f, 0.2f, 0.5f};
    float windStrength = 0.1f;
} windParams;

struct RenderParams {
    float cylNormalAngle = 0.7f;
    float bgColor[3] = {0.12f, 0.12f, 0.18f};
    bool showSkybox = true;
    bool enableCulling = true;
    bool enableA2C = true;
    float rimLightStrength = 0.25f;
    float aoMin = 0.15f;
    bool rotateLight = true;
    float lightSpeed = 0.5f;
} renderParams;

struct JumpState {
    bool active = false;
    float yOffset = 0.0f;
    float yVelocity = 0.0f;
    float jumpStrength = 5.0f;
    float gravity = 8.0f;
} jumpState;

struct RunState {
    bool active = false;
    float angle = 0.0f;       // current angle on circle (radians)
    float radius = 2.0f;      // circle radius
    float speed = 3.0f;       // angular speed (rad/s)
    float prevX = 0.0f;
    float prevZ = 0.0f;
} runState;

const float SPHERE_RADIUS = 1.0f;

void framebufferSizeCallback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    // Don't process mouse on ImGui windows
    if (ImGui::GetIO().WantCaptureMouse) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        leftMousePressed = (action == GLFW_PRESS);
        if (leftMousePressed) glfwGetCursorPos(window, &lastMouseX, &lastMouseY);
    }
    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        rightMousePressed = (action == GLFW_PRESS);
    }
}

void cursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
    curMouseX = xpos;
    curMouseY = ypos;
    if (ImGui::GetIO().WantCaptureMouse) return;
    if (leftMousePressed && !rightMousePressed) {
        float dx = (float)(xpos - lastMouseX);
        float dy = (float)(ypos - lastMouseY);
        rotationY += dx * 0.5f;
        rotationX += dy * 0.5f;
        rotationX = glm::clamp(rotationX, -89.0f, 89.0f);
        lastMouseX = xpos;
        lastMouseY = ypos;
    }
}

void scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    cameraDistance -= (float)yoffset * 0.3f;
    cameraDistance = glm::clamp(cameraDistance, 1.5f, 10.0f);
}

bool raySphereIntersect(glm::vec3 rayOrigin, glm::vec3 rayDir, glm::vec3 center,
                        float radius, glm::vec3& hitPoint) {
    glm::vec3 oc = rayOrigin - center;
    float a = glm::dot(rayDir, rayDir);
    float b = 2.0f * glm::dot(oc, rayDir);
    float c = glm::dot(oc, oc) - radius * radius;
    float discriminant = b * b - 4.0f * a * c;
    if (discriminant >= 0.0f) {
        float t = (-b - std::sqrt(discriminant)) / (2.0f * a);
        if (t > 0.0f) { hitPoint = rayOrigin + rayDir * t; return true; }
    }
    float tClosest = -glm::dot(oc, rayDir) / a;
    tClosest = std::max(tClosest, 0.1f);
    hitPoint = rayOrigin + rayDir * tClosest;
    return false;
}

glm::vec3 screenToWorldRay(double mx, double my, int winWidth, int winHeight,
                           const glm::mat4& projection, const glm::mat4& view) {
    float ndcX = (2.0f * (float)mx / (float)winWidth) - 1.0f;
    float ndcY = 1.0f - (2.0f * (float)my / (float)winHeight);
    glm::vec4 clipCoords(ndcX, ndcY, -1.0f, 1.0f);
    glm::mat4 invProj = glm::inverse(projection);
    glm::vec4 eyeCoords = invProj * clipCoords;
    eyeCoords = glm::vec4(eyeCoords.x, eyeCoords.y, -1.0f, 0.0f);
    glm::mat4 invView = glm::inverse(view);
    glm::vec3 worldRay = glm::vec3(invView * eyeCoords);
    return glm::normalize(worldRay);
}

std::string getShaderPath(const std::string& filename) {
    return "../shaders/" + filename;
}

int main() {
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 8);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT,
        "Fur Rendering + ImGui", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwGetCursorPos(window, &curMouseX, &curMouseY);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // ============================================================
    // ImGui initialization
    // ============================================================
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.Alpha = 0.92f;

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 430");

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    Shader baseShader(getShaderPath("base.vert"), getShaderPath("base.frag"));
    ComputeShader hairCompute(getShaderPath("hair.comp"));
    Shader hairShader(getShaderPath("hair.vert"), getShaderPath("hair.frag"));
    Shader skyShader(getShaderPath("sky.vert"), getShaderPath("sky.frag"));

    unsigned int skyVAO, skyVBO;
    {
        float quadVerts[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
        glGenVertexArrays(1, &skyVAO);
        glGenBuffers(1, &skyVBO);
        glBindVertexArray(skyVAO);
        glBindBuffer(GL_ARRAY_BUFFER, skyVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }

    HanhanHeadMesh head(SPHERE_RADIUS, 64, 32);

    // Ground plane
    const float GROUND_Y = -SPHERE_RADIUS * HanhanHeadMesh::SY;
    const float GROUND_SIZE = 12.0f;
    unsigned int groundVAO, groundVBO;
    {
        // position(3) + normal(3) + texcoord(2) per vertex, matching Vertex layout
        float g = GROUND_SIZE;
        float y = GROUND_Y;
        float groundVerts[] = {
            // pos                 normal          texcoord
            -g, y, -g,   0, 1, 0,   0, 0,
             g, y, -g,   0, 1, 0,   1, 0,
             g, y,  g,   0, 1, 0,   1, 1,
            -g, y, -g,   0, 1, 0,   0, 0,
             g, y,  g,   0, 1, 0,   1, 1,
            -g, y,  g,   0, 1, 0,   0, 1,
        };
        glGenVertexArrays(1, &groundVAO);
        glGenBuffers(1, &groundVBO);
        glBindVertexArray(groundVAO);
        glBindBuffer(GL_ARRAY_BUFFER, groundVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(groundVerts), groundVerts, GL_STATIC_DRAW);
        int stride = 8 * sizeof(float);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glBindVertexArray(0);
    }

    // Generate hair (will be re-generated when params change)
    HairGenerator hairGenLong, hairGenShort;
    auto regenerateHair = [&]() {
        hairGenLong = HairGenerator();
        hairGenLong.generate(SPHERE_RADIUS, hairParams.numStrands,
                             hairParams.hairLength * hairParams.longLengthMul, 42,
                             hairParams.thickness, hairParams.gravity, hairParams.dirJitterScale,
                             hairParams.weight, hairParams.wanderStrength);
        hairGenShort = HairGenerator();
        hairGenShort.generate(SPHERE_RADIUS, hairParams.numStrands,
                              hairParams.hairLength * hairParams.shortLengthMul, 12345,
                              hairParams.thickness, hairParams.gravity, hairParams.dirJitterScale,
                              hairParams.weight, hairParams.wanderStrength);
    };
    regenerateHair();

    // Stats SSBO
    GLuint statsSSBO;
    glGenBuffers(1, &statsSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, statsSSBO);
    unsigned int statsInit[3] = {0, 0, 0};
    glBufferData(GL_SHADER_STORAGE_BUFFER, sizeof(statsInit), statsInit, GL_DYNAMIC_READ);

    // FPS tracking
    double lastFPSTime = glfwGetTime();
    int frameCount = 0;
    float currentFPS = 0.0f;
    unsigned int lastRendered = 0, lastCulledBack = 0, lastCulledFrustum = 0;

    double lastFrameTime = glfwGetTime();
    glm::vec3 smoothedVelocity(0.0f);

    // ============================================================
    // Render loop
    // ============================================================
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        float deltaTime = (float)(currentTime - lastFrameTime);
        lastFrameTime = currentTime;
        deltaTime = glm::clamp(deltaTime, 0.0f, 0.05f); // cap to avoid huge jumps

        // Update jump physics
        if (jumpState.active) {
            jumpState.yVelocity -= jumpState.gravity * deltaTime;
            jumpState.yOffset += jumpState.yVelocity * deltaTime;
            if (jumpState.yOffset <= 0.0f && jumpState.yVelocity < 0.0f) {
                jumpState.yOffset = 0.0f;
                jumpState.yVelocity = 0.0f;
                jumpState.active = false;
            }
        }

        // Update run physics (circular path)
        if (runState.active) {
            runState.prevX = runState.radius * sinf(runState.angle);
            runState.prevZ = runState.radius * cosf(runState.angle) - runState.radius;
            runState.angle += runState.speed * deltaTime;
            if (runState.angle >= 2.0f * glm::pi<float>()) {
                runState.angle = 0.0f;
                runState.prevX = 0.0f;
                runState.prevZ = 0.0f;
                runState.active = false;
            }
        }

        glfwPollEvents();
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        // Regenerate hair if params changed
        if (hairParams.needRegenerate) {
            regenerateHair();
            hairParams.needRegenerate = false;
        }

        // ============================================================
        // ImGui frame
        // ============================================================
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // Control panel
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(360, 800), ImGuiCond_FirstUseEver);
        ImGui::Begin("Fur Rendering Controls");

        // --- Stats ---
        if (ImGui::CollapsingHeader("Stats", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("FPS: %.1f", currentFPS);
            ImGui::Text("Draw Calls: %d", renderParams.enableA2C ? 4 : 6);
            int totalStrands = hairGenLong.numStrands + hairGenShort.numStrands;
            ImGui::Text("Strands: %u rendered / %u culled", lastRendered, lastCulledBack + lastCulledFrustum);
            ImGui::Text("Total: %d  Verts/strand: %d", totalStrands, hairGenLong.vertsPerStrand);
        }
        ImGui::Separator();

        // --- Hair Generation ---
        if (ImGui::CollapsingHeader("Hair Generation")) {
            bool changed = false;
            changed |= ImGui::SliderInt("Strand Count", &hairParams.numStrands, 1000, 50000);
            changed |= ImGui::SliderFloat("Base Length", &hairParams.hairLength, 0.1f, 3.0f);
            changed |= ImGui::SliderFloat("Long Mul", &hairParams.longLengthMul, 0.05f, 1.0f);
            changed |= ImGui::SliderFloat("Short Mul", &hairParams.shortLengthMul, 0.02f, 0.5f);
            changed |= ImGui::SliderFloat("Thickness", &hairParams.thickness, 0.001f, 0.03f, "%.4f");
            changed |= ImGui::SliderFloat("Gravity", &hairParams.gravity, 0.0f, 2.0f);
            changed |= ImGui::SliderFloat("Weight", &hairParams.weight, 0.0f, 3.0f);
            changed |= ImGui::SliderFloat("Dir Jitter", &hairParams.dirJitterScale, 0.0f, 10.0f);
            if (changed) hairParams.needRegenerate = true;
            ImGui::SliderFloat("Frizz", &hairParams.frizzStrength, 0.0f, 0.15f, "%.3f");
            ImGui::SliderFloat("Frizz Freq", &hairParams.frizzFrequency, 1.0f, 15.0f);
            changed = false;
            changed |= ImGui::SliderFloat("Wander", &hairParams.wanderStrength, 0.0f, 0.15f, "%.3f");
            if (changed) hairParams.needRegenerate = true;
            if (ImGui::Button("Regenerate")) hairParams.needRegenerate = true;
        }
        ImGui::Separator();

        // --- Melanin Color ---
        if (ImGui::CollapsingHeader("Melanin Color", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Melanin", &melaninParams.melanin, 0.0f, 1.5f);
            ImGui::SliderFloat("Melanin Redness", &melaninParams.melaninRedness, 0.0f, 1.0f);
            ImGui::SliderFloat("Melanin Randomize", &melaninParams.melaninRandomize, 0.0f, 0.5f);
            ImGui::SliderFloat("Randomize Scale", &melaninParams.randomizeScale, 0.1f, 5.0f);
            ImGui::SliderFloat("Randomize Weight", &melaninParams.randomizeWeight, 0.0f, 1.0f);
        }
        ImGui::Separator();

        // --- Darken & Age ---
        if (ImGui::CollapsingHeader("Darken & Age")) {
            ImGui::SliderFloat("Darken Weight", &melaninParams.darkenWeight, 0.0f, 1.0f);
            ImGui::SliderFloat("Age", &melaninParams.age, 0.0f, 1.0f);
            ImGui::SliderFloat("Age Scale", &melaninParams.ageScale, 0.0f, 1.0f);
            ImGui::SliderFloat("Age Weight", &melaninParams.ageWeight, 0.0f, 1.0f);
        }
        ImGui::Separator();

        // --- Dye ---
        if (ImGui::CollapsingHeader("Dye Color")) {
            ImGui::ColorEdit3("Dye Color", melaninParams.dyeColor);
            ImGui::SliderFloat("Dye Amount", &melaninParams.dyeAmount, 0.0f, 1.0f);
            ImGui::SliderFloat("Dye Randomize", &melaninParams.dyeRandomize, 0.0f, 0.5f);
        }
        ImGui::Separator();

        // --- Specular ---
        if (ImGui::CollapsingHeader("Specular")) {
            ImGui::SliderFloat("Roughness", &specularParams.roughness, 0.01f, 1.0f);
            ImGui::SliderFloat("IOR", &specularParams.ior, 1.0f, 3.0f);
            ImGui::SliderFloat("Shift", &specularParams.shift, -0.5f, 0.5f);
            ImGui::ColorEdit3("Lobe 1 Tint", specularParams.lobe1Tint);
            ImGui::ColorEdit3("Lobe 2 Tint", specularParams.lobe2Tint);
            ImGui::SliderFloat("Diffuse Weight", &specularParams.diffuseWeight, 0.0f, 1.0f);
        }
        ImGui::Separator();

        // --- Transmission ---
        if (ImGui::CollapsingHeader("Transmission")) {
            ImGui::SliderFloat("Trans Weight", &transmissionParams.weight, 0.0f, 2.0f);
            ImGui::ColorEdit3("Trans Tint", transmissionParams.tint);
        }
        ImGui::Separator();

        // --- Emission ---
        if (ImGui::CollapsingHeader("Emission")) {
            ImGui::SliderFloat("Emit Strength", &emissionParams.strength, 0.0f, 5.0f);
            ImGui::ColorEdit3("Emit Color", emissionParams.color);
            ImGui::SliderFloat("Emit Opacity", &emissionParams.opacity, 0.0f, 1.0f);
        }
        ImGui::Separator();

        // --- Light & Wind ---
        if (ImGui::CollapsingHeader("Light & Wind")) {
            ImGui::SliderFloat3("Light Pos", specularParams.lightPos, -10.0f, 10.0f);
            ImGui::ColorEdit3("Light Color", specularParams.lightColor);
            ImGui::Checkbox("Rotate Light", &renderParams.rotateLight);
            if (renderParams.rotateLight)
                ImGui::SliderFloat("Light Speed", &renderParams.lightSpeed, 0.1f, 3.0f);
            ImGui::SliderFloat3("Wind Dir", windParams.windDir, -1.0f, 1.0f);
            ImGui::SliderFloat("Wind Strength", &windParams.windStrength, 0.0f, 1.0f);
        }
        ImGui::Separator();

        // --- Interaction ---
        if (ImGui::CollapsingHeader("Interaction")) {
            ImGui::SliderFloat("Radius", &interactRadius, 0.05f, 5.0f);
            ImGui::SliderFloat("Push Strength", &interactStrength, 0.1f, 5.0f);
        }
        ImGui::Separator();

        // --- Jump ---
        if (ImGui::CollapsingHeader("Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("Jump")) {
                if (!jumpState.active) {
                    jumpState.active = true;
                    jumpState.yVelocity = jumpState.jumpStrength;
                    jumpState.yOffset = 0.0f;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Run")) {
                if (!runState.active) {
                    runState.active = true;
                    runState.angle = 0.0f;
                    runState.prevX = 0.0f;
                    runState.prevZ = 0.0f;
                }
            }
            ImGui::SliderFloat("Jump Strength", &jumpState.jumpStrength, 1.0f, 8.0f);
            ImGui::SliderFloat("Jump Gravity", &jumpState.gravity, 2.0f, 20.0f);
            ImGui::SliderFloat("Run Radius", &runState.radius, 0.5f, 5.0f);
            ImGui::SliderFloat("Run Speed", &runState.speed, 1.0f, 10.0f);
        }
        ImGui::Separator();

        // --- Render ---
        if (ImGui::CollapsingHeader("Rendering")) {
            ImGui::ColorEdit3("Body Color", colorParams.bodyColor);
            ImGui::SliderFloat("Cylinder Normal", &renderParams.cylNormalAngle, 0.0f, 1.5f);
            ImGui::ColorEdit3("Background", renderParams.bgColor);
            ImGui::Checkbox("Skybox", &renderParams.showSkybox);
            ImGui::Checkbox("GPU Culling", &renderParams.enableCulling);
            ImGui::Checkbox("Alpha-to-Coverage", &renderParams.enableA2C);
            ImGui::SliderFloat("Rim Light", &renderParams.rimLightStrength, 0.0f, 2.0f);
            ImGui::SliderFloat("AO Min (Root)", &renderParams.aoMin, 0.0f, 0.5f);
            ImGui::SliderFloat("Camera Dist", &cameraDistance, 1.5f, 10.0f);
        }

        ImGui::End();
        ImGui::Render();

        // ============================================================
        // Rendering
        // ============================================================
        glClearColor(renderParams.bgColor[0], renderParams.bgColor[1], renderParams.bgColor[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        int winWidth, winHeight;
        glfwGetWindowSize(window, &winWidth, &winHeight);
        int fbWidth, fbHeight;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        float aspect = (float)fbWidth / (float)(fbHeight > 0 ? fbHeight : 1);

        glm::mat4 projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        float camX = cameraDistance * cosf(glm::radians(rotationX)) * sinf(glm::radians(rotationY));
        float camY = cameraDistance * sinf(glm::radians(rotationX));
        float camZ = cameraDistance * cosf(glm::radians(rotationX)) * cosf(glm::radians(rotationY));
        glm::vec3 cameraPos(camX, camY, camZ);
        glm::mat4 view = glm::lookAt(cameraPos, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        // Skybox
        if (renderParams.showSkybox) {
            glDepthMask(GL_FALSE);
            glDisable(GL_DEPTH_TEST);
            skyShader.use();
            skyShader.setMat4("invViewProj", glm::inverse(projection * view));
            skyShader.setFloat("time", (float)glfwGetTime());
            glBindVertexArray(skyVAO);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glBindVertexArray(0);
            glDepthMask(GL_TRUE);
            glEnable(GL_DEPTH_TEST);
        }

        // Mouse interaction
        if (rightMousePressed && !ImGui::GetIO().WantCaptureMouse) {
            interactRayOrigin = cameraPos;
            interactRayDir = screenToWorldRay(curMouseX, curMouseY, winWidth, winHeight, projection, view);
            interactActive = true;
        } else {
            interactActive = false;
        }

        // Model offset (jump + run)
        float runX = 0.0f, runZ = 0.0f;
        glm::vec3 modelVelocity(0.0f);
        if (runState.active) {
            runX = runState.radius * sinf(runState.angle);
            runZ = runState.radius * cosf(runState.angle) - runState.radius;
            // Velocity = derivative of position (tangent to circle)
            modelVelocity.x = runState.radius * runState.speed * cosf(runState.angle);
            modelVelocity.z = -runState.radius * runState.speed * sinf(runState.angle);
        }
        modelVelocity.y = jumpState.yVelocity;

        glm::vec3 modelOffset(runX, jumpState.yOffset, runZ);
        glm::mat4 modelMatrix = glm::translate(glm::mat4(1.0f), modelOffset);

        // Smooth velocity for hair inertia (avoid snap on landing/stopping)
        float smoothing = 1.0f - expf(-12.0f * deltaTime);
        smoothedVelocity = glm::mix(smoothedVelocity, modelVelocity, smoothing);

        // Compute Shader
        glm::vec3 cameraDir = glm::normalize(-cameraPos);
        glm::mat4 viewProj = projection * view;
        glm::vec3 wDir = glm::normalize(glm::vec3(windParams.windDir[0], windParams.windDir[1], windParams.windDir[2]));

        unsigned int zero[3] = {0, 0, 0};
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, statsSSBO);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(zero), zero);

        auto dispatchHair = [&](HairGenerator& gen) {
            hairCompute.use();
            hairCompute.setVec3("cameraPos", cameraPos);
            hairCompute.setVec3("cameraDir", cameraDir);
            hairCompute.setMat4("viewProj", viewProj);
            hairCompute.setInt("numStrands", gen.numStrands);
            hairCompute.setInt("vertsPerStrand", gen.vertsPerStrand);
            hairCompute.setFloat("time", (float)glfwGetTime());
            hairCompute.setVec3("windDir", wDir);
            hairCompute.setFloat("windStrength", windParams.windStrength);
            hairCompute.setVec3("interactRayOrigin", interactRayOrigin);
            hairCompute.setVec3("interactRayDir", interactRayDir);
            hairCompute.setFloat("interactRadius", interactRadius);
            hairCompute.setFloat("interactStrength", interactStrength);
            hairCompute.setInt("interactActive", interactActive ? 1 : 0);
            hairCompute.setFloat("cylNormalAngle", renderParams.cylNormalAngle);
            hairCompute.setInt("enableCulling", renderParams.enableCulling ? 1 : 0);
            hairCompute.setVec3("modelOffset", modelOffset);
            hairCompute.setVec3("modelVelocity", smoothedVelocity);
            hairCompute.setFloat("frizzStrength", hairParams.frizzStrength);
            hairCompute.setFloat("frizzFrequency", hairParams.frizzFrequency);
            gen.bindForCompute();
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, statsSSBO);
            unsigned int wg = (gen.numStrands + 63) / 64;
            hairCompute.dispatch(wg);
            hairCompute.barrier();
        };
        dispatchHair(hairGenLong);
        dispatchHair(hairGenShort);

        // Compute animated light position
        glm::vec3 lightPosBase(specularParams.lightPos[0], specularParams.lightPos[1], specularParams.lightPos[2]);
        if (renderParams.rotateLight) {
            float angle = (float)glfwGetTime() * renderParams.lightSpeed;
            float cosA = cosf(angle), sinA = sinf(angle);
            float lx = lightPosBase.x * cosA - lightPosBase.z * sinA;
            float lz = lightPosBase.x * sinA + lightPosBase.z * cosA;
            lightPosBase = glm::vec3(lx, lightPosBase.y, lz);
        }

        // Base mesh
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        baseShader.use();
        baseShader.setMat4("model", modelMatrix);
        baseShader.setMat4("view", view);
        baseShader.setMat4("projection", projection);
        baseShader.setVec3("lightPos", lightPosBase);
        baseShader.setVec3("viewPos", cameraPos);
        baseShader.setVec3("baseColor", glm::vec3(colorParams.bodyColor[0], colorParams.bodyColor[1], colorParams.bodyColor[2]));
        baseShader.setVec3("modelOffset", modelOffset);
        head.draw();

        // Ground plane (static, identity model matrix)
        baseShader.setMat4("model", glm::mat4(1.0f));
        baseShader.setVec3("baseColor", glm::vec3(0.25f, 0.22f, 0.2f));
        baseShader.setVec3("modelOffset", glm::vec3(0.0f));
        glBindVertexArray(groundVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);

        // Hair
        hairShader.use();
        hairShader.setMat4("view", view);
        hairShader.setMat4("projection", projection);
        hairShader.setVec3("viewPos", cameraPos);

        // Light
        hairShader.setVec3("lightPos", lightPosBase);
        hairShader.setVec3("lightColor", glm::vec3(specularParams.lightColor[0], specularParams.lightColor[1], specularParams.lightColor[2]));

        // Melanin
        hairShader.setFloat("melanin", melaninParams.melanin);
        hairShader.setFloat("melaninRedness", melaninParams.melaninRedness);
        hairShader.setFloat("melaninRandomize", melaninParams.melaninRandomize);
        hairShader.setFloat("randomizeScale", melaninParams.randomizeScale);
        hairShader.setFloat("randomizeWeight", melaninParams.randomizeWeight);
        hairShader.setFloat("darkenWeight", melaninParams.darkenWeight);

        // Age
        hairShader.setFloat("age", melaninParams.age);
        hairShader.setFloat("ageScale", melaninParams.ageScale);
        hairShader.setFloat("ageWeight", melaninParams.ageWeight);

        // Dye
        hairShader.setVec3("dyeColor", glm::vec3(melaninParams.dyeColor[0], melaninParams.dyeColor[1], melaninParams.dyeColor[2]));
        hairShader.setFloat("dyeAmount", melaninParams.dyeAmount);
        hairShader.setFloat("dyeRandomize", melaninParams.dyeRandomize);

        // Specular
        hairShader.setFloat("specularRoughness", specularParams.roughness);
        hairShader.setFloat("specularIOR", specularParams.ior);
        hairShader.setFloat("specularShift", specularParams.shift);
        hairShader.setVec3("lobeSpecularTint", glm::vec3(specularParams.lobe1Tint[0], specularParams.lobe1Tint[1], specularParams.lobe1Tint[2]));
        hairShader.setVec3("lobeSpecular2Tint", glm::vec3(specularParams.lobe2Tint[0], specularParams.lobe2Tint[1], specularParams.lobe2Tint[2]));
        hairShader.setFloat("diffuseWeight", specularParams.diffuseWeight);

        // Transmission
        hairShader.setFloat("transmissionWeight", transmissionParams.weight);
        hairShader.setVec3("transmissionTint", glm::vec3(transmissionParams.tint[0], transmissionParams.tint[1], transmissionParams.tint[2]));

        // Emission
        hairShader.setFloat("emissionStrength", emissionParams.strength);
        hairShader.setVec3("emissionColor", glm::vec3(emissionParams.color[0], emissionParams.color[1], emissionParams.color[2]));
        hairShader.setFloat("emissionOpacity", emissionParams.opacity);

        // Rim Light & AO
        hairShader.setFloat("rimLightStrength", renderParams.rimLightStrength);
        hairShader.setFloat("aoMin", renderParams.aoMin);

        auto drawHairLayer = [&](HairGenerator& gen) { gen.draw(); };

        if (renderParams.enableA2C) {
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
            glEnable(GL_MULTISAMPLE);
            glDisable(GL_CULL_FACE);
            hairShader.setInt("alphaPass", 2);
            drawHairLayer(hairGenLong);
            drawHairLayer(hairGenShort);
            glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        } else {
            // Two-pass fallback
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            hairShader.setInt("alphaPass", 0);
            drawHairLayer(hairGenLong);
            drawHairLayer(hairGenShort);

            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_CULL_FACE);
            hairShader.setInt("alphaPass", 1);
            drawHairLayer(hairGenLong);
            drawHairLayer(hairGenShort);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }

        // Read stats
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, statsSSBO);
        unsigned int statsData[3];
        glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(statsData), statsData);
        lastRendered = statsData[0];
        lastCulledBack = statsData[1];
        lastCulledFrustum = statsData[2];

        // FPS
        frameCount++;
        double now = glfwGetTime();
        if (now - lastFPSTime >= 0.5) {
            currentFPS = (float)frameCount / (float)(now - lastFPSTime);
            lastFPSTime = now;
            frameCount = 0;
        }

        // Render ImGui on top
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwTerminate();
    return 0;
}
