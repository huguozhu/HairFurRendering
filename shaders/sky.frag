#version 430 core

out vec4 FragColor;
in vec3 WorldDir;

uniform float time;

#define PI 3.14159265359

// Hash functions for procedural noise
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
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

void main()
{
    vec3 dir = normalize(WorldDir);
    float y = dir.y;

    // === Clear morning sky gradient ===
    vec3 zenithColor  = vec3(0.22, 0.45, 0.85);  // bright blue zenith
    vec3 midColor     = vec3(0.45, 0.65, 0.92);   // light blue
    vec3 horizonColor = vec3(0.75, 0.82, 0.90);   // pale blue-white horizon
    vec3 sunHorizon   = vec3(0.95, 0.85, 0.65);   // warm golden near sun

    float t = clamp(y, -0.1, 1.0);
    t = (t + 0.1) / 1.1;

    vec3 sky;
    if (t < 0.1) {
        // Below horizon: ground fog color
        sky = mix(vec3(0.7, 0.75, 0.8), horizonColor, t / 0.1);
    } else if (t < 0.35) {
        sky = mix(horizonColor, midColor, (t - 0.1) / 0.25);
    } else {
        sky = mix(midColor, zenithColor, (t - 0.35) / 0.65);
    }

    // === Sun (low on horizon, morning position) ===
    vec3 sunDir = normalize(vec3(0.6, 0.15, 0.8));
    float sunDot = max(dot(dir, sunDir), 0.0);

    // Sun disk
    float sunDisk = smoothstep(0.9975, 0.999, sunDot);
    vec3 sunColor = vec3(1.0, 0.95, 0.8);
    sky += sunDisk * sunColor * 3.0;

    // Sun halo (warm golden glow)
    float sunHalo = pow(sunDot, 24.0);
    sky += sunHalo * vec3(0.9, 0.7, 0.3) * 0.5;

    // Wide atmospheric scatter near sun
    float atmosGlow = pow(sunDot, 4.0);
    sky += atmosGlow * vec3(0.3, 0.2, 0.08) * 0.3;

    // Horizon warmth near sun direction
    float horizonWarm = pow(sunDot, 2.0) * smoothstep(0.2, 0.0, y);
    sky = mix(sky, sunHorizon, horizonWarm * 0.4);

    // === Thin morning clouds ===
    if (y > -0.05) {
        vec2 cloudUV = dir.xz / (0.4 + y) * 2.5;
        cloudUV += vec2(time * 0.006, time * 0.002);

        float cloud = fbm(cloudUV * 2.5);
        cloud = smoothstep(0.4, 0.7, cloud);

        // Morning clouds: bright white lit by sun
        vec3 cloudBright = vec3(1.0, 0.97, 0.92);
        vec3 cloudShadow = vec3(0.65, 0.7, 0.78);
        vec3 cloudColor = mix(cloudShadow, cloudBright, sunDot * 0.5 + 0.5);
        float cloudAlpha = cloud * smoothstep(-0.05, 0.15, y) * 0.35;

        sky = mix(sky, cloudColor, cloudAlpha);
    }

    // Tone mapping
    sky = sky / (sky + vec3(1.0));

    FragColor = vec4(sky, 1.0);
}
