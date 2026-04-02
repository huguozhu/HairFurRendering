#version 430 core

out vec4 FragColor;
in vec3 WorldDir;

uniform float time;

#define PI 3.14159265359

// Hash functions for procedural noise
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float hash(vec3 p) {
    return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}

// Value noise
float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
               mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

// Fractal Brownian Motion for clouds
float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise(p);
        p *= 2.0;
        a *= 0.5;
    }
    return v;
}

// Stars
float stars(vec3 dir) {
    vec3 p = dir * 300.0;
    vec3 id = floor(p);
    float h = hash(id);
    if (h > 0.985) {
        vec3 fp = fract(p) - 0.5;
        float d = length(fp);
        float brightness = smoothstep(0.15, 0.0, d) * (h - 0.985) * 66.0;
        // Twinkle
        brightness *= 0.7 + 0.3 * sin(time * (2.0 + h * 5.0) + h * 100.0);
        return brightness;
    }
    return 0.0;
}

void main()
{
    vec3 dir = normalize(WorldDir);
    float y = dir.y;

    // === Sky gradient ===
    // Deep space at zenith, warm at horizon
    vec3 zenithColor  = vec3(0.02, 0.02, 0.08);  // near-black deep blue
    vec3 midColor     = vec3(0.08, 0.05, 0.25);   // deep purple
    vec3 horizonColor = vec3(0.35, 0.15, 0.25);   // warm purple-pink
    vec3 glowColor    = vec3(0.6, 0.25, 0.12);    // orange glow at horizon

    float t = clamp(y, -0.2, 1.0);
    t = (t + 0.2) / 1.2; // remap to 0~1

    vec3 sky;
    if (t < 0.15) {
        // Below horizon / horizon glow
        sky = mix(glowColor, horizonColor, t / 0.15);
    } else if (t < 0.4) {
        sky = mix(horizonColor, midColor, (t - 0.15) / 0.25);
    } else {
        sky = mix(midColor, zenithColor, (t - 0.4) / 0.6);
    }

    // === Sun glow ===
    vec3 sunDir = normalize(vec3(0.5, -0.05, 0.8));
    float sunDot = max(dot(dir, sunDir), 0.0);
    // Sun disk
    float sunDisk = smoothstep(0.997, 0.999, sunDot);
    vec3 sunColor = vec3(1.0, 0.85, 0.6);
    sky += sunDisk * sunColor * 2.0;
    // Sun halo
    float sunHalo = pow(sunDot, 32.0);
    sky += sunHalo * vec3(0.5, 0.25, 0.1) * 0.6;
    // Wider atmospheric glow
    float atmosGlow = pow(sunDot, 4.0);
    sky += atmosGlow * vec3(0.2, 0.08, 0.04) * 0.4;

    // === Clouds ===
    if (y > -0.1) {
        // Project direction onto a dome
        vec2 cloudUV = dir.xz / (0.3 + y) * 2.0;
        cloudUV += vec2(time * 0.008, time * 0.003); // slow drift

        float cloud = fbm(cloudUV * 3.0);
        cloud = smoothstep(0.35, 0.65, cloud);

        // Clouds lit by sun
        vec3 cloudColor = mix(vec3(0.12, 0.06, 0.15), vec3(0.5, 0.3, 0.25), sunDot * 0.5 + 0.5);
        float cloudAlpha = cloud * smoothstep(-0.1, 0.1, y) * 0.6;

        sky = mix(sky, cloudColor, cloudAlpha);
    }

    // === Stars (only visible in darker areas) ===
    float darkness = 1.0 - clamp(t * 2.0, 0.0, 1.0);
    if (darkness > 0.1 && y > 0.0) {
        float s = stars(dir);
        sky += s * darkness * vec3(0.9, 0.9, 1.0);
    }

    // === Aurora hint (subtle) ===
    if (y > 0.2) {
        float aurora = sin(dir.x * 8.0 + time * 0.3) * cos(dir.z * 6.0 + time * 0.2);
        aurora = smoothstep(0.3, 0.8, aurora) * smoothstep(0.2, 0.5, y) * 0.15;
        sky += aurora * vec3(0.1, 0.6, 0.4);
    }

    // Tone mapping
    sky = sky / (sky + vec3(1.0));

    FragColor = vec4(sky, 1.0);
}
