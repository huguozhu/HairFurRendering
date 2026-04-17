#version 430 core

out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;
in vec3 Tangent;
in float VCoord;    // 0 = root, 1 = tip
in float ColorSeed; // per-strand random [0,1]

// ============================================================
// Uniforms - All controllable via ImGui
// ============================================================

// Camera & Light
uniform vec3 lightPos;
uniform vec3 lightColor;
uniform vec3 viewPos;

// --- Melanin Color System ---
uniform float melanin;           // 0=blonde, 0.5=brown, 1.0=black
uniform float melaninRedness;    // pheomelanin ratio: 0=cool, 1=warm/red
uniform float melaninRandomize;  // per-strand melanin variation amount
uniform float randomizeScale;    // frequency of randomization
uniform float randomizeWeight;   // blend weight of randomization

// --- Darken Strands ---
uniform float darkenWeight;      // how much to darken some strands (0=none, 1=full)

// --- Age (Gray Hair) ---
uniform float age;               // 0=young, 1=fully gray/white
uniform float ageScale;          // per-strand age variation
uniform float ageWeight;         // blend weight of age effect

// --- Transmission ---
uniform float transmissionWeight; // amount of backlit transmission
uniform vec3 transmissionTint;    // color tint for transmitted light

// --- Specular ---
uniform float specularRoughness; // roughness of primary highlight
uniform float specularIOR;       // index of refraction (1.55 typical for hair)
uniform float specularShift;     // tangent shift for primary highlight
uniform vec3 lobeSpecularTint;   // primary lobe color tint
uniform vec3 lobeSpecular2Tint;  // secondary lobe color tint

// --- Diffuse ---
uniform float diffuseWeight;     // strength of diffuse component

// --- Dye ---
uniform vec3 dyeColor;           // artificial dye color
uniform float dyeRandomize;      // per-strand dye variation
uniform float dyeAmount;         // 0=natural, 1=fully dyed (replaces Dye Fade ramp)

// --- Emission ---
uniform float emissionStrength;  // emission intensity
uniform vec3 emissionColor;      // emission color
uniform float emissionOpacity;   // emission opacity (replaces ramp, based on VCoord)

// --- Rim Light ---
uniform float rimLightStrength;

// --- Ambient Occlusion ---
uniform float aoMin;   // minimum AO at root (darker = more occlusion)

// --- Render ---
uniform int alphaPass;

// ============================================================
// Constants & Helpers
// ============================================================
#define PI 3.14159265359

float hash1(float n) { return fract(sin(n) * 43758.5453); }
float hash2(float a, float b) { return fract(sin(a * 127.1 + b * 311.7) * 43758.5453); }
vec3 hash3(float n) { return vec3(hash1(n), hash1(n + 127.1), hash1(n + 269.5)); }

// ============================================================
// Melanin-Based Hair Color
// Physically-based: eumelanin (brown/black) + pheomelanin (red/yellow)
// ============================================================
vec3 melaninToAbsorption(float eumelanin, float pheomelanin) {
    // Absorption coefficients from [d'Eon et al. 2011]
    // Eumelanin: absorbs blue strongly, gives brown/black
    vec3 euAbs = vec3(0.419, 0.697, 1.37);
    // Pheomelanin: absorbs blue/green, gives red/yellow
    vec3 phAbs = vec3(0.187, 0.4, 1.05);

    return euAbs * eumelanin + phAbs * pheomelanin;
}

vec3 computeHairColor(float strandSeed) {
    // Per-strand melanin variation
    float randVal = hash2(strandSeed * randomizeScale, 42.0) * 2.0 - 1.0;
    float strandMelanin = melanin + randVal * melaninRandomize * randomizeWeight;
    strandMelanin = clamp(strandMelanin, 0.0, 1.5);

    // Split into eumelanin and pheomelanin
    float eumelanin = strandMelanin * (1.0 - melaninRedness * 0.5);
    float pheomelanin = strandMelanin * melaninRedness;

    // Compute absorption -> color
    vec3 absorption = melaninToAbsorption(eumelanin, pheomelanin);
    vec3 baseColor = exp(-absorption);

    // --- Darken Strands ---
    float darkenRamp = smoothstep(0.3, 0.7, hash1(strandSeed * 13.7));
    baseColor *= mix(1.0, 0.4 + 0.6 * (1.0 - darkenRamp), darkenWeight);

    // --- Age (gray/white) ---
    float strandAge = age + (hash1(strandSeed * 7.3) * 2.0 - 1.0) * ageScale;
    strandAge = clamp(strandAge, 0.0, 1.0);
    float ageFactor = smoothstep(0.0, 1.0, strandAge) * ageWeight;
    vec3 grayColor = vec3(0.7, 0.7, 0.72); // slightly cool gray
    baseColor = mix(baseColor, grayColor, ageFactor);

    // --- Dye ---
    float strandDye = dyeAmount + (hash1(strandSeed * 19.1) * 2.0 - 1.0) * dyeRandomize * 0.3;
    strandDye = clamp(strandDye, 0.0, 1.0);
    // Dye: uniform per strand (no fade along length)
    baseColor = mix(baseColor, dyeColor, strandDye);

    return baseColor;
}

// Apply root-to-tip color gradient: roots darker, tips lighter/warmer
vec3 applyStrandGradient(vec3 baseColor, float vCoord) {
    vec3 rootColor = baseColor * 0.35;                       // deep dark roots
    vec3 tipColor  = baseColor + vec3(0.06, 0.04, 0.02);    // lighten & warm tips
    return mix(rootColor, tipColor, smoothstep(0.0, 0.8, vCoord));
}

// ============================================================
// Fresnel - from IOR
// ============================================================
float fresnelDielectric(float cosTheta, float eta) {
    float sinThetaT2 = (1.0 - cosTheta * cosTheta) / (eta * eta);
    if (sinThetaT2 > 1.0) return 1.0; // total internal reflection
    float cosThetaT = sqrt(max(0.0, 1.0 - sinThetaT2));
    float rs = (cosTheta - eta * cosThetaT) / (cosTheta + eta * cosThetaT);
    float rp = (eta * cosTheta - cosThetaT) / (eta * cosTheta + cosThetaT);
    return 0.5 * (rs * rs + rp * rp);
}

// ============================================================
// Kajiya-Kay Anisotropic Specular
// ============================================================
float anisotropicSpec(vec3 T, vec3 H, float roughness) {
    float TdotH = dot(T, H);
    float sinTH = sqrt(max(0.0, 1.0 - TdotH * TdotH));
    float exponent = min(2.0 / max(roughness * roughness, 0.001), 40.0); // cap for softer, wider highlights
    return pow(sinTH, exponent);
}

vec3 shiftTangent(vec3 T, vec3 N, float shift) {
    return normalize(T + N * shift);
}

// ============================================================
// Main Shading
// ============================================================
void main()
{
    vec3 T = normalize(Tangent);
    vec3 N = normalize(Normal);
    vec3 L = normalize(lightPos - FragPos);
    vec3 V = normalize(viewPos - FragPos);
    vec3 H = normalize(L + V);

    if (dot(N, V) < 0.0) N = -N;
    vec3 B = normalize(cross(T, N));

    // ======== Hair Color from Melanin ========
    vec3 hairColor = computeHairColor(ColorSeed);
    hairColor = applyStrandGradient(hairColor, VCoord);

    // Per-strand tangent shift variation (large range so neighbors have different highlight positions)
    float strandShift = (hash1(ColorSeed * 777.0) - 0.5) * 0.25;
    // Per-strand brightness variation: some strands naturally brighter/darker
    float strandBrightness = 0.75 + hash1(ColorSeed * 331.0) * 0.5; // 0.75~1.25

    // ======== Diffuse (Kajiya-Kay) ========
    float kajiyaDiffuse = sqrt(max(0.0, 1.0 - dot(L, T) * dot(L, T)));
    // Wrap lighting for softer look
    float NdotL = dot(N, L);
    float wrapDiffuse = max(NdotL + 0.4, 0.0) / 1.4;
    float finalDiffuse = mix(kajiyaDiffuse, wrapDiffuse, 0.5) * diffuseWeight;

    // ======== Primary Specular (R lobe) ========
    vec3 T1 = shiftTangent(T, N, specularShift + strandShift);
    float spec1 = anisotropicSpec(T1, H, specularRoughness);
    float F1 = fresnelDielectric(max(dot(V, H), 0.0), specularIOR);
    vec3 specTint = mix(hairColor, lobeSpecularTint, 0.4); // 60% hair color + 40% tint
    vec3 primarySpec = specTint * spec1 * F1 * 1.8;

    // ======== Secondary Specular (TRT lobe) ========
    float secondaryShift = -specularShift * 0.5 + strandShift;
    float secondaryRoughness = specularRoughness * 1.5 + 0.05; // broader
    vec3 T2 = shiftTangent(T, N, secondaryShift);
    float spec2 = anisotropicSpec(T2, H, secondaryRoughness);
    float F2 = fresnelDielectric(max(dot(V, H), 0.0), specularIOR);
    // Secondary picks up hair color
    vec3 secondarySpec = lobeSpecular2Tint * hairColor * spec2 * F2 * 0.6;

    // ======== Transmission (TT lobe) ========
    vec3 transColor = vec3(0.0);
    {
        float scatter = max(0.0, -dot(L, V));
        scatter = pow(scatter, 2.5);
        // Beer-Lambert through fiber
        vec3 absorption = melaninToAbsorption(
            melanin * (1.0 - melaninRedness * 0.5),
            melanin * melaninRedness);
        vec3 transmit = exp(-absorption * 0.8);
        transColor = transmissionTint * transmit * scatter * transmissionWeight * lightColor;
    }

    // ======== Multiple Scattering ========
    // Depth-dependent: roots receive more scattered light from surrounding hair
    float scatterDepth = 1.0 - VCoord; // 1 at root, 0 at tip
    vec3 multiScatter = hairColor * lightColor * 0.15 * (0.5 + 0.5 * scatterDepth);
    // Backlit forward scatter: stronger when looking toward light through hair volume
    float backlit = pow(max(0.0, dot(L, -V)), 3.0);
    multiScatter += hairColor * lightColor * 0.12 * backlit * scatterDepth;
    multiScatter += hairColor * lightColor * 0.08 * wrapDiffuse;

    // ======== Rim Light (Fresnel-based, wider and softer) ========
    float rimFresnel = pow(1.0 - max(dot(N, V), 0.0), 2.0);
    vec3 rimColor = hairColor * lightColor * rimFresnel * rimLightStrength;

    // ======== Ambient Occlusion (strand-based) ========
    // Root is deeply occluded, tip is exposed
    float ao = mix(aoMin, 1.0, smoothstep(0.0, 0.5, VCoord));

    // ======== Emission ========
    // Emission: uniform along strand
    vec3 emit = emissionColor * emissionStrength;

    // ======== Combine ========
    // Hemisphere ambient: sky color from above, ground bounce from below
    vec3 skyColor    = vec3(0.12, 0.15, 0.22);
    vec3 groundColor = vec3(0.06, 0.05, 0.04);
    float hemiBlend  = N.y * 0.5 + 0.5; // 0=down, 1=up
    vec3 ambient = mix(groundColor, skyColor, hemiBlend) * hairColor * 0.6;
    // Fill light: subtle blue tint, stronger toward tips (exposed)
    vec3 fillLight = hairColor * vec3(0.08, 0.08, 0.15) * (0.3 + 0.7 * VCoord);
    vec3 diffuse = finalDiffuse * hairColor * lightColor * strandBrightness;
    vec3 specular = (primarySpec + secondarySpec) * lightColor * strandBrightness;

    vec3 result = (ambient * ao + fillLight + diffuse + specular + transColor + multiScatter + rimColor) * ao + emit;

    // ACES tone mapping
    result = result * (2.51 * result + 0.03) / (result * (2.43 * result + 0.59) + 0.14);
    result = clamp(result, 0.0, 1.0);

    // Alpha: tip fade-out for natural strand endings
    float alpha = mix(1.0, 0.0, smoothstep(0.6, 1.0, VCoord));

    if (alphaPass == 0) {
        if (alpha < 0.8) discard;
        FragColor = vec4(result, 1.0);
    } else if (alphaPass == 1) {
        if (alpha >= 0.8) discard;
        FragColor = vec4(result, alpha);
    } else {
        float a2c = clamp((alpha - 0.15) / 0.85, 0.0, 1.0);
        FragColor = vec4(result, a2c);
    }
}
