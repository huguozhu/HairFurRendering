#version 330 core
out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;

uniform vec3 lightPos;
uniform vec3 viewPos;
uniform vec3 baseColor;
uniform vec3 modelOffset;

// Smooth circle SDF
float circle(vec2 p, vec2 center, float radius) {
    return length(p - center) - radius;
}

// Ellipse SDF approximation
float ellipse(vec2 p, vec2 center, vec2 radii) {
    vec2 d = (p - center) / radii;
    return length(d) - 1.0;
}

void main()
{
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(lightPos - FragPos);
    vec3 viewDir = normalize(viewPos - FragPos);

    // Phong lighting
    float ambientStrength = 0.35;
    vec3 ambient = ambientStrength * baseColor;

    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * baseColor;

    float specularStrength = 0.15;
    vec3 reflectDir = reflect(-lightDir, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 16.0);
    vec3 specular = specularStrength * spec * vec3(1.0);

    vec3 color = ambient + diffuse + specular;

    // ========== Face features (Hanhan style) ==========
    // Use local-space position (subtract model offset) for face features
    vec3 p = FragPos - modelOffset;

    // Only draw features on the front face (z > 0.3)
    if (p.z > 0.3 && norm.z > 0.3) {
        vec2 faceUV = vec2(p.x, p.y);

        // --- Eyes ---
        // Left eye (white part)
        float eyeWhiteL = circle(faceUV, vec2(-0.24, 0.18), 0.16);
        // Right eye (white part)
        float eyeWhiteR = circle(faceUV, vec2(0.24, 0.18), 0.16);

        // Left pupil (black)
        float pupilL = circle(faceUV, vec2(-0.22, 0.16), 0.09);
        // Right pupil (black)
        float pupilR = circle(faceUV, vec2(0.22, 0.16), 0.09);

        // Left eye highlight (white dot)
        float highlightL = circle(faceUV, vec2(-0.19, 0.20), 0.03);
        // Right eye highlight
        float highlightR = circle(faceUV, vec2(0.25, 0.20), 0.03);

        // --- Nose ---
        float nose = ellipse(faceUV, vec2(0.0, -0.02), vec2(0.07, 0.05));

        // --- Mouth (smile arc) ---
        float mouthOuter = circle(faceUV, vec2(0.0, -0.02), 0.18);
        float mouthInner = circle(faceUV, vec2(0.0, 0.02), 0.18);
        float mouthMask = (faceUV.y < -0.08) ? 1.0 : 0.0; // only below nose
        float mouth = max(mouthOuter, -mouthInner);

        // --- Cheek blush ---
        float blushL = circle(faceUV, vec2(-0.38, -0.02), 0.1);
        float blushR = circle(faceUV, vec2(0.38, -0.02), 0.1);

        // Apply features
        // Eye whites
        if (eyeWhiteL < 0.0 || eyeWhiteR < 0.0) {
            color = vec3(0.95, 0.95, 0.97);
        }
        // Pupils
        if (pupilL < 0.0 || pupilR < 0.0) {
            color = vec3(0.05, 0.05, 0.08);
        }
        // Eye highlights
        if (highlightL < 0.0 || highlightR < 0.0) {
            color = vec3(1.0, 1.0, 1.0);
        }
        // Nose
        if (nose < 0.0) {
            color = vec3(0.08, 0.06, 0.06);
        }
        // Mouth smile
        if (mouth < 0.012 && mouth > -0.012 && mouthMask > 0.5) {
            color = vec3(0.1, 0.08, 0.08);
        }
        // Cheek blush
        if (blushL < 0.0) {
            float t = smoothstep(0.0, -0.1, blushL);
            color = mix(color, vec3(0.9, 0.45, 0.45), t * 0.35);
        }
        if (blushR < 0.0) {
            float t = smoothstep(0.0, -0.1, blushR);
            color = mix(color, vec3(0.9, 0.45, 0.45), t * 0.35);
        }
    }

    FragColor = vec4(color, 1.0);
}
