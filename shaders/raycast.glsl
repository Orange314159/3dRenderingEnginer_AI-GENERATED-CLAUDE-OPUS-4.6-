#version 430 core
// ============================================================
//  raycast.glsl — Progressive GPU path tracer
//  BVH-accelerated triangle intersection + analytic Cornell Box
//  One sample per pixel per frame, accumulated over time.
// ============================================================

#ifdef VERTEX_SHADER

layout(location = 0) in vec2 aPos;

void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
}

#endif

// ============================================================

#ifdef FRAGMENT_SHADER

out vec4 FragColor;

// ---- Uniforms ----
uniform vec2  resolution;
uniform float time;
uniform int   frameCount;
uniform int   triCount;
uniform int   bvhNodeCount;

uniform mat4 invView;
uniform mat4 invProjection;
uniform mat4 meshModel;
uniform mat4 inverseMeshModel;

// ---- SSBOs ----
// Triangle data: 6 vec4s per triangle (pos0, norm0, pos1, norm1, pos2, norm2)
layout(std430, binding = 0) buffer TriangleBuffer {
    vec4 triData[];
};
// BVH nodes: 3 vec4s per node
//   [0] = (min.xyz, intBitsToFloat(left))
//   [1] = (max.xyz, intBitsToFloat(right))
//   [2] = (intBitsToFloat(triStart), intBitsToFloat(triCount), 0, 0)
layout(std430, binding = 1) buffer BVHBuffer {
    vec4 bvhData[];
};

// Accumulation image (progressive)
layout(rgba32f, binding = 0) uniform image2D accumTex;

// ---- Constants ----
#define PI       3.14159265359
#define EPSILON  0.0005
#define MAX_BOUNCES 5
#define BVH_STACK_SIZE 32

// ---- Cornell Box geometry (matches raster renderBox) ----
//   Floor    Y = -1.5    white (0.8)
//   Ceiling  Y =  2.5    white (0.8)
//   Left     X = -2.5    red   (0.7, 0.1, 0.1)
//   Right    X =  2.5    green (0.1, 0.7, 0.1)
//   Back     Z = -5.0    white (0.8)
//   Light    Y =  2.49   emission (centered at (0, 2.49, -2))

const vec3  LIGHT_CENTER   = vec3(0.0, 2.49, -2.0);
const vec2  LIGHT_HALF     = vec2(0.5, 0.5);     // half-extents
const vec3  LIGHT_NORMAL   = vec3(0.0, -1.0, 0.0);
const vec3  LIGHT_EMISSION = vec3(20.0);
const float LIGHT_AREA     = 4.0 * LIGHT_HALF.x * LIGHT_HALF.y; // 1.0

// ---- RNG (PCG hash) ----
uint rngState;

uint pcgHash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word  = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float rand() {
    rngState = pcgHash(rngState);
    return float(rngState) / 4294967296.0;
}

// ---- Structures ----
struct Ray {
    vec3 origin;
    vec3 dir;
};

struct HitInfo {
    bool  hit;
    float t;
    vec3  pos;
    vec3  normal;
    vec3  albedo;
    vec3  emission;
};

// ---- Hemisphere sampling (cosine-weighted) ----
vec3 cosineHemisphere(vec3 n) {
    float r1  = rand();
    float r2  = rand();
    float phi = 2.0 * PI * r1;
    float cosT = sqrt(r2);
    float sinT = sqrt(1.0 - r2);

    // Build orthonormal basis around n
    vec3 w = n;
    vec3 a = (abs(w.x) > 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 u = normalize(cross(a, w));
    vec3 v = cross(w, u);

    return normalize(u * cos(phi) * sinT + v * sin(phi) * sinT + w * cosT);
}

// ---- Axis-aligned rectangle intersection ----
// axis: 0=X, 1=Y, 2=Z
// val:  plane coordinate on that axis
// Returns t, or -1
float hitRect(vec3 ro, vec3 rd, int axis, float val,
              int axA, int axB, vec2 minAB, vec2 maxAB) {
    float denom = rd[axis];
    if (abs(denom) < 1e-8) return -1.0;
    float t = (val - ro[axis]) / denom;
    if (t < EPSILON) return -1.0;
    vec3 p = ro + rd * t;
    if (p[axA] >= minAB.x && p[axA] <= maxAB.x &&
        p[axB] >= minAB.y && p[axB] <= maxAB.y)
        return t;
    return -1.0;
}

// ---- Cornell Box intersection ----
HitInfo intersectBox(vec3 ro, vec3 rd) {
    HitInfo h;
    h.hit = false;
    h.t   = 1e30;
    h.emission = vec3(0.0);

    float t;

    // Area light (test FIRST — it's at Y=2.49, just below ceiling)
    t = hitRect(ro, rd, 1, 2.49,  0, 2,
                vec2(LIGHT_CENTER.x - LIGHT_HALF.x, LIGHT_CENTER.z - LIGHT_HALF.y),
                vec2(LIGHT_CENTER.x + LIGHT_HALF.x, LIGHT_CENTER.z + LIGHT_HALF.y));
    if (t > 0.0 && t < h.t) {
        h.hit = true; h.t = t;
        h.pos    = ro + rd * t;
        h.normal = LIGHT_NORMAL;
        h.albedo = vec3(1.0);
        h.emission = LIGHT_EMISSION;
    }

    // Floor  Y = -1.5
    t = hitRect(ro, rd, 1, -1.5,  0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) {
        h.hit = true; h.t = t;
        h.pos    = ro + rd * t;
        h.normal = vec3(0.0, 1.0, 0.0);
        h.albedo = vec3(0.8);
        h.emission = vec3(0.0);
    }

    // Ceiling  Y = 2.5
    t = hitRect(ro, rd, 1, 2.5,  0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) {
        h.hit = true; h.t = t;
        h.pos    = ro + rd * t;
        h.normal = vec3(0.0, -1.0, 0.0);
        h.albedo = vec3(0.8);
        h.emission = vec3(0.0);
    }

    // Left wall  X = -2.5  (red)
    t = hitRect(ro, rd, 0, -2.5,  1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) {
        h.hit = true; h.t = t;
        h.pos    = ro + rd * t;
        h.normal = vec3(1.0, 0.0, 0.0);
        h.albedo = vec3(0.7, 0.1, 0.1);
        h.emission = vec3(0.0);
    }

    // Right wall  X = 2.5  (green)
    t = hitRect(ro, rd, 0, 2.5,  1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) {
        h.hit = true; h.t = t;
        h.pos    = ro + rd * t;
        h.normal = vec3(-1.0, 0.0, 0.0);
        h.albedo = vec3(0.1, 0.7, 0.1);
        h.emission = vec3(0.0);
    }

    // Back wall  Z = -5.0
    t = hitRect(ro, rd, 2, -5.0,  0, 1, vec2(-2.5, -1.5), vec2(2.5, 2.5));
    if (t > 0.0 && t < h.t) {
        h.hit = true; h.t = t;
        h.pos    = ro + rd * t;
        h.normal = vec3(0.0, 0.0, 1.0);
        h.albedo = vec3(0.8);
        h.emission = vec3(0.0);
    }

    return h;
}

// ---- Möller-Trumbore triangle intersection ----
bool hitTriangle(vec3 ro, vec3 rd, vec3 v0, vec3 v1, vec3 v2,
                 out float ot, out float ou, out float ov) {
    vec3 e1 = v1 - v0;
    vec3 e2 = v2 - v0;
    vec3 pvec = cross(rd, e2);
    float det = dot(e1, pvec);
    if (abs(det) < 1e-8) return false;

    float invDet = 1.0 / det;
    vec3 tvec = ro - v0;
    ou = dot(tvec, pvec) * invDet;
    if (ou < 0.0 || ou > 1.0) return false;

    vec3 qvec = cross(tvec, e1);
    ov = dot(rd, qvec) * invDet;
    if (ov < 0.0 || ou + ov > 1.0) return false;

    ot = dot(e2, qvec) * invDet;
    return ot > EPSILON;
}

// ---- AABB ray intersection ----
bool hitAABB(vec3 ro, vec3 invRd, vec3 bmin, vec3 bmax, float tMax) {
    vec3 t0 = (bmin - ro) * invRd;
    vec3 t1 = (bmax - ro) * invRd;
    vec3 tmin = min(t0, t1);
    vec3 tmax = max(t0, t1);
    float enter = max(max(tmin.x, tmin.y), tmin.z);
    float exit_ = min(min(tmax.x, tmax.y), tmax.z);
    return enter <= exit_ && exit_ >= 0.0 && enter < tMax;
}

// ---- BVH traversal (iterative, stack-based) ----
// Works in MESH-LOCAL (model) space.
// Returns hit info in model space.
HitInfo traceBVH(vec3 ro, vec3 rd) {
    HitInfo best;
    best.hit = false;
    best.t   = 1e30;

    if (triCount == 0 || bvhNodeCount == 0) return best;

    vec3 invRd = 1.0 / rd;

    int stack[BVH_STACK_SIZE];
    int sp = 0;
    stack[sp++] = 0; // root

    while (sp > 0 && sp < BVH_STACK_SIZE) {
        int idx = stack[--sp];

        vec3 bmin  = bvhData[idx * 3 + 0].xyz;
        int  left  = floatBitsToInt(bvhData[idx * 3 + 0].w);
        vec3 bmax  = bvhData[idx * 3 + 1].xyz;
        int  right = floatBitsToInt(bvhData[idx * 3 + 1].w);
        int  tStart = floatBitsToInt(bvhData[idx * 3 + 2].x);
        int  tCount = floatBitsToInt(bvhData[idx * 3 + 2].y);

        if (!hitAABB(ro, invRd, bmin, bmax, best.t))
            continue;

        if (left == -1) {
            // Leaf — test triangles
            for (int i = tStart; i < tStart + tCount; i++) {
                vec3 v0 = triData[i * 6 + 0].xyz;
                vec3 v1 = triData[i * 6 + 2].xyz;
                vec3 v2 = triData[i * 6 + 4].xyz;

                float ht, hu, hv;
                if (hitTriangle(ro, rd, v0, v1, v2, ht, hu, hv) && ht < best.t) {
                    vec3 n0 = triData[i * 6 + 1].xyz;
                    vec3 n1 = triData[i * 6 + 3].xyz;
                    vec3 n2 = triData[i * 6 + 5].xyz;

                    best.hit    = true;
                    best.t      = ht;
                    best.pos    = ro + rd * ht;
                    best.normal = normalize(n0 * (1.0 - hu - hv) + n1 * hu + n2 * hv);
                    best.albedo = vec3(0.6, 0.75, 0.9); // match raster objectColor
                    best.emission = vec3(0.0);
                }
            }
        } else {
            // Interior — push children
            if (sp < BVH_STACK_SIZE - 1) {
                stack[sp++] = left;
                stack[sp++] = right;
            }
        }
    }

    return best;
}

// ---- Full scene intersection ----
// Mesh is in model space; we transform the ray before BVH traversal,
// then transform the result back to world space.
HitInfo intersectScene(vec3 ro, vec3 rd) {
    // 1. Cornell Box (world space)
    HitInfo best = intersectBox(ro, rd);

    // 2. Mesh (transform ray into model space)
    vec3 mRo = (inverseMeshModel * vec4(ro, 1.0)).xyz;
    vec3 mRd = normalize((inverseMeshModel * vec4(rd, 0.0)).xyz);

    HitInfo meshHit = traceBVH(mRo, mRd);

    if (meshHit.hit) {
        // Transform hit back to world space
        vec3 worldPos = (meshModel * vec4(meshHit.pos, 1.0)).xyz;
        float worldT  = length(worldPos - ro);

        if (worldT < best.t) {
            best.hit      = true;
            best.t        = worldT;
            best.pos      = worldPos;
            // Normal: transform by transpose(inverse(model)) = transpose(inverseMeshModel)
            best.normal   = normalize(mat3(transpose(inverseMeshModel)) * meshHit.normal);
            best.albedo   = meshHit.albedo;
            best.emission = vec3(0.0);
        }
    }

    return best;
}

// ---- Shadow test (any-hit) ----
bool isOccluded(vec3 ro, vec3 rd, float maxDist) {
    // Box planes — quick inline checks
    float t;

    // Floor
    t = hitRect(ro, rd, 1, -1.5,  0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < maxDist) return true;
    // Ceiling
    t = hitRect(ro, rd, 1, 2.5,  0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < maxDist) return true;
    // Left
    t = hitRect(ro, rd, 0, -2.5,  1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < maxDist) return true;
    // Right
    t = hitRect(ro, rd, 0, 2.5,  1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < maxDist) return true;
    // Back
    t = hitRect(ro, rd, 2, -5.0,  0, 1, vec2(-2.5, -1.5), vec2(2.5, 2.5));
    if (t > 0.0 && t < maxDist) return true;

    // Mesh
    vec3 mRo = (inverseMeshModel * vec4(ro, 1.0)).xyz;
    vec3 mRd = normalize((inverseMeshModel * vec4(rd, 0.0)).xyz);
    HitInfo mh = traceBVH(mRo, mRd);
    if (mh.hit) {
        vec3 wp = (meshModel * vec4(mh.pos, 1.0)).xyz;
        if (length(wp - ro) < maxDist) return true;
    }

    return false;
}

// ---- Direct light sampling (Next Event Estimation) ----
vec3 sampleDirectLight(vec3 hitPos, vec3 hitNormal, vec3 albedo) {
    // Pick uniform random point on the area light rectangle
    vec3 sample_ = LIGHT_CENTER + vec3(
        (rand() - 0.5) * 2.0 * LIGHT_HALF.x,
        0.0,
        (rand() - 0.5) * 2.0 * LIGHT_HALF.y
    );

    vec3  toLight  = sample_ - hitPos;
    float dist2    = dot(toLight, toLight);
    float dist     = sqrt(dist2);
    vec3  lightDir = toLight / dist;

    float cosHit   = dot(hitNormal, lightDir);
    float cosLight = dot(LIGHT_NORMAL, -lightDir);

    if (cosHit <= 0.0 || cosLight <= 0.0) return vec3(0.0);

    // Shadow ray
    if (isOccluded(hitPos + hitNormal * EPSILON, lightDir, dist - 2.0 * EPSILON))
        return vec3(0.0);

    // Lambertian BRDF = albedo / PI
    // Light PDF = 1 / LIGHT_AREA
    // Contribution = (albedo/PI) * emission * cosHit * cosLight * LIGHT_AREA / dist^2
    return (albedo / PI) * LIGHT_EMISSION * cosHit * cosLight * LIGHT_AREA / dist2;
}

// ---- Path tracing ----
vec3 pathTrace(Ray ray) {
    vec3 color      = vec3(0.0);
    vec3 throughput = vec3(1.0);

    for (int bounce = 0; bounce < MAX_BOUNCES; bounce++) {
        HitInfo hit = intersectScene(ray.origin, ray.dir);

        if (!hit.hit) {
            // Miss — dark environment (Cornell Box is enclosed)
            color += throughput * vec3(0.005);
            break;
        }

        // Only count emission on the first camera ray (bounce 0)
        // to avoid double-counting with NEE on subsequent bounces.
        if (bounce == 0) {
            color += throughput * hit.emission;
        }

        // If we hit the light on a bounce, stop (NEE already accounted for it)
        if (hit.emission.r > 0.0) break;

        // Ensure normal faces the ray
        if (dot(hit.normal, ray.dir) > 0.0)
            hit.normal = -hit.normal;

        // Direct light sampling (NEE)
        color += throughput * sampleDirectLight(hit.pos, hit.normal, hit.albedo);

        // Indirect: cosine-weighted hemisphere bounce
        vec3 newDir = cosineHemisphere(hit.normal);
        throughput *= hit.albedo;

        // Russian roulette after 2 bounces
        if (bounce >= 2) {
            float p = max(max(throughput.r, throughput.g), throughput.b);
            if (p < 0.01) break;
            if (rand() > p) break;
            throughput /= p;
        }

        ray.origin = hit.pos + hit.normal * EPSILON;
        ray.dir    = newDir;
    }

    return max(color, vec3(0.0));
}

// ---- Entry point ----
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);

    // Seed RNG: unique per pixel + frame
    uint pixelIdx = uint(pixel.y) * uint(resolution.x) + uint(pixel.x);
    rngState = pcgHash(pixelIdx ^ pcgHash(uint(frameCount) * 719393u));

    // Sub-pixel jitter for anti-aliasing
    vec2 jitter = vec2(rand(), rand()) - 0.5;
    vec2 uv = (vec2(pixel) + 0.5 + jitter) / resolution * 2.0 - 1.0;

    // Generate camera ray
    vec4 clipPos = vec4(uv, -1.0, 1.0);
    vec4 viewPos = invProjection * clipPos;
    viewPos = vec4(viewPos.xyz / viewPos.w, 1.0);

    vec3 rayOrigin = (invView * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    vec3 rayDir    = normalize((invView * vec4(normalize(viewPos.xyz), 0.0)).xyz);

    // Trace
    vec3 sample_ = pathTrace(Ray(rayOrigin, rayDir));

    // Clamp fireflies
    float lum = dot(sample_, vec3(0.2126, 0.7152, 0.0722));
    if (lum > 30.0) sample_ *= 30.0 / lum;

    // Progressive accumulation
    vec4 prev = imageLoad(accumTex, pixel);
    vec4 accumulated;
    if (frameCount == 0) {
        accumulated = vec4(sample_, 1.0);
    } else {
        accumulated = prev + vec4(sample_, 1.0);
    }
    imageStore(accumTex, pixel, accumulated);

    // Output averaged, tone-mapped result
    vec3 result = accumulated.rgb / max(accumulated.a, 1.0);

    // Reinhard tone mapping
    result = result / (result + vec3(1.0));

    // Gamma correction
    result = pow(result, vec3(1.0 / 2.2));

    FragColor = vec4(result, 1.0);
}

#endif
