#version 430 core
// ============================================================
//  skybox.glsl — Procedural deep-space skybox
//  Gradient background with animated star field
// ============================================================

#ifdef VERTEX_SHADER

layout(location = 0) in vec2 aPos;
out vec2 vCoord;

void main() {
    vCoord = aPos;
    gl_Position = vec4(aPos, 1.0, 1.0);
}

#endif

// ============================================================

#ifdef FRAGMENT_SHADER

in vec2 vCoord;
out vec4 FragColor;

uniform mat4  invView;
uniform mat4  invProjection;
uniform float time;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void main() {
    // Reconstruct world-space ray direction
    vec4 clip = vec4(vCoord, -1.0, 1.0);
    vec4 eye  = invProjection * clip;
    eye = vec4(eye.xy, -1.0, 0.0);
    vec3 dir = normalize((invView * eye).xyz);

    // Vertical gradient
    float t   = dir.y * 0.5 + 0.5;
    vec3  sky = mix(vec3(0.02, 0.01, 0.05), vec3(0.0, 0.0, 0.02), t);

    // Star field on two "layers" (xz projection)
    for (int layer = 0; layer < 2; layer++) {
        float scale = (layer == 0) ? 80.0 : 40.0;
        float guard = (layer == 0) ? 0.97 : 0.985;

        vec2 uv = dir.xz / (abs(dir.y) + 0.01) * scale;
        vec2 id = floor(uv);
        float h = hash(id + float(layer) * 100.0);

        if (h > guard) {
            float twinkle = 0.5 + 0.5 * sin(time * (1.5 + h * 3.0) + h * 200.0);
            vec2  center  = id + 0.5;
            float d       = length(uv - center);
            float glow    = smoothstep(0.4, 0.0, d) * twinkle;
            sky += vec3(glow) * mix(vec3(1.0), vec3(0.6, 0.8, 1.0), h);
        }
    }

    FragColor = vec4(sky, 1.0);
}

#endif
